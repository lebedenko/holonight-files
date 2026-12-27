#include "places_model.h"

#include "directory_fixtures.h"
#include "settings_fixtures.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QScopeGuard>
#include <QSemaphore>
#include <QSignalSpy>
#include <QTest>
#include <QThread>
#include <QTimer>
#include <QTranslator>

#include <gtest/gtest.h>
#include <memory>

using Origin = PlacesModel::Origin;
using Status = PlacesModel::Status;
using files_test::FakePlaceAvailabilityChecker;
using files_test::fixturePattern;
using files_test::RecordingWarningSink;
using files_test::writeFile;

struct PlacesModelTestAccess {
  static void deliverObsolete(PlacesModel& model, quint64 placeId) { model.deliverResult(placeId, 1, true); }
  static void deliverStartupResult(PlacesModel& model, int row, bool available) {
    model.deliverResult(model.places_[row].id, 0, available);
  }
};

namespace {

class PlaceTranslator : public QTranslator {
 public:
  [[nodiscard]] bool isEmpty() const override { return false; }
  QString translate(const char* context, const char* source, const char* /*disambiguation*/, int /*n*/) const override {
    return QByteArray(context) == "PlacesModel" ? QString("translated-%1").arg(source) : QString();
  }
};

// Builds a PlacesModel over an isolated fixture: a temp "home" directory, an optional
// user-dirs.dirs and an optional places.toml, with an injected checker/warning sink.
struct ModelFixture {
  QTemporaryDir home{fixturePattern("places-model")};
  QTemporaryDir config{fixturePattern("places-model-config")};
  QTemporaryDir data{fixturePattern("places-model-data")};
  std::shared_ptr<FakePlaceAvailabilityChecker> checker = std::make_shared<FakePlaceAvailabilityChecker>();
  std::shared_ptr<RecordingWarningSink> warnings = std::make_shared<RecordingWarningSink>();

  [[nodiscard]] bool valid() const { return home.isValid() && config.isValid() && data.isValid(); }
  [[nodiscard]] QString userDirsPath() const { return config.filePath("user-dirs.dirs"); }
  [[nodiscard]] QString placesPath() const { return data.filePath("places.toml"); }
  void writeUserDirs(const QByteArray& content) const { writeFile(config, "user-dirs.dirs", content); }
  void writePlaces(const QByteArray& content) const { writeFile(data, "places.toml", content); }

  [[nodiscard]] std::unique_ptr<PlacesModel> build() const {
    return std::make_unique<PlacesModel>(home.path(), userDirsPath(), placesPath(), checker, warnings, nullptr);
  }
};

QModelIndex idx(const PlacesModel& model, int row) { return model.index(row); }

}  // namespace

TEST(PlacesModel, HomeIsAlwaysFirstRowCheckingThenAvailable) {
  ModelFixture fixture;
  ASSERT_TRUE(fixture.valid());
  const auto model = fixture.build();
  ASSERT_GE(model->rowCount(), 2);
  EXPECT_EQ(model->data(idx(*model, 0), PlacesModel::NameRole).toString(), "Home");
  EXPECT_EQ(model->data(idx(*model, 0), PlacesModel::PathRole).toString(), fixture.home.path());
  EXPECT_EQ(model->data(idx(*model, 0), PlacesModel::IconNameRole).toString(), "user-home");
  EXPECT_EQ(model->data(idx(*model, 0), PlacesModel::OriginRole).value<Origin>(), Origin::Home);
  EXPECT_EQ(model->data(idx(*model, 0), PlacesModel::StatusRole).value<Status>(), Status::Checking);
}

TEST(PlacesModel, XdgDirectoriesOrderedTranslatedAndIconed) {
  ModelFixture fixture;
  ASSERT_TRUE(fixture.valid());
  for (const auto& name :
       {"Desktop", "Documents", "Downloads", "Pictures", "Music", "Videos", "Projects", "Templates", "Public"}) {
    QDir(fixture.home.path()).mkdir(name);
  }
  fixture.writeUserDirs(
      "XDG_PUBLICSHARE_DIR=\"$HOME/Public\"\n"
      "XDG_DESKTOP_DIR=\"$HOME/Desktop\"\n"
      "XDG_PROJECTS_DIR=\"$HOME/Projects\"\n"
      "XDG_TEMPLATES_DIR=\"$HOME/Templates\"\n"
      "XDG_VIDEOS_DIR=\"$HOME/Videos\"\n"
      "XDG_MUSIC_DIR=\"$HOME/Music\"\n"
      "XDG_PICTURES_DIR=\"$HOME/Pictures\"\n"
      "XDG_DOWNLOAD_DIR=\"$HOME/Downloads\"\n"
      "XDG_DOCUMENTS_DIR=\"$HOME/Documents\"\n");
  PlaceTranslator translator;
  QCoreApplication::installTranslator(&translator);
  const auto model = fixture.build();
  QCoreApplication::removeTranslator(&translator);
  ASSERT_EQ(model->rowCount(), 11);
  const QStringList names{
      "translated-Home",  "translated-Desktop", "translated-Documents", "translated-Downloads", "translated-Pictures",
      "translated-Music", "translated-Videos",  "translated-Projects",  "translated-Templates", "translated-Public",
  };
  const QStringList icons{
      "user-home",    "user-desktop",  "folder-documents",   "folder-download",  "folder-pictures",
      "folder-music", "folder-videos", "folder-development", "folder-templates", "folder-publicshare",
  };
  EXPECT_EQ(model->data(idx(*model, 0), PlacesModel::OriginRole).value<Origin>(), Origin::Home);
  for (int i = 0; i < names.size(); ++i) {
    EXPECT_EQ(model->data(idx(*model, i), PlacesModel::NameRole).toString(), names[i]) << i;
    EXPECT_EQ(model->data(idx(*model, i), PlacesModel::IconNameRole).toString(), icons[i]) << i;
    if (i > 0) {
      EXPECT_EQ(model->data(idx(*model, i), PlacesModel::OriginRole).value<Origin>(), Origin::XdgUserDirectory) << i;
    }
  }
}

TEST(PlacesModel, PlaceIconsMapKeysEqualStandardPlacePathsAndIcons) {
  ModelFixture fixture;
  ASSERT_TRUE(fixture.valid());
  fixture.writeUserDirs("XDG_DOCUMENTS_DIR=\"$HOME/Documents\"\nXDG_DOWNLOAD_DIR=\"$HOME/Downloads\"\n");
  fixture.writePlaces("version = 1\n[[bookmarks]]\nname = \"Work\"\npath = \"/srv/work\"\n");
  const auto model = fixture.build();
  const auto icons = model->placeIcons();
  ASSERT_NE(icons, nullptr);
  ASSERT_EQ(model->rowCount(), 5);  // Home, Documents, Downloads, one bookmark
  EXPECT_EQ(icons->size(), 3);      // bookmarks never enter the map
  for (int row = 0; row < 3; ++row) {
    const auto path = model->data(idx(*model, row), PlacesModel::PathRole).toString();
    ASSERT_TRUE(icons->contains(path)) << path.toStdString();
    EXPECT_EQ(icons->value(path), model->data(idx(*model, row), PlacesModel::IconNameRole).toString());
  }
}

TEST(PlacesModel, MissingUserDirsFileHasNoFallbackOnlyHomeAndBookmarks) {
  ModelFixture fixture;
  ASSERT_TRUE(fixture.valid());
  fixture.writePlaces("version = 1\n[[bookmarks]]\npath = \"" + fixture.home.filePath("bm").toUtf8() + "\"\n");
  QDir(fixture.home.path()).mkdir("bm");
  const auto model = fixture.build();
  ASSERT_EQ(model->rowCount(), 3);
  EXPECT_EQ(model->data(idx(*model, 0), PlacesModel::OriginRole).value<Origin>(), Origin::Home);
  EXPECT_EQ(model->data(idx(*model, 1), PlacesModel::OriginRole).value<Origin>(), Origin::Bookmark);
}

TEST(PlacesModel, MissingPlacesFileIsSilentAndCreatesNothing) {
  ModelFixture fixture;
  ASSERT_TRUE(fixture.valid());
  const auto model = fixture.build();
  for (int i = 0; i < model->rowCount(); ++i) {
    EXPECT_NE(model->data(idx(*model, i), PlacesModel::OriginRole).value<Origin>(), Origin::Bookmark);
  }
  EXPECT_FALSE(QFile::exists(fixture.placesPath()));
  EXPECT_TRUE(fixture.warnings->messages.isEmpty());
}

TEST(PlacesModel, BookmarksLoadInFileOrderAfterXdgWithSpacingFlag) {
  ModelFixture fixture;
  ASSERT_TRUE(fixture.valid());
  QDir(fixture.home.path()).mkdir("Desktop");
  fixture.writeUserDirs("XDG_DESKTOP_DIR=\"$HOME/Desktop\"\n");
  QDir(fixture.home.path()).mkdir("bm1");
  QDir(fixture.home.path()).mkdir("bm2");
  fixture.writePlaces("version = 1\n[[bookmarks]]\npath = \"" + fixture.home.filePath("bm1").toUtf8() +
                      "\"\n[[bookmarks]]\npath = \"" + fixture.home.filePath("bm2").toUtf8() + "\"\n");
  const auto model = fixture.build();
  ASSERT_EQ(model->rowCount(), 5);  // Home, Desktop, bm1, bm2
  EXPECT_EQ(model->data(idx(*model, 0), PlacesModel::StartsBookmarksRole).toBool(), false);
  EXPECT_EQ(model->data(idx(*model, 1), PlacesModel::StartsBookmarksRole).toBool(), false);
  EXPECT_EQ(model->data(idx(*model, 2), PlacesModel::StartsBookmarksRole).toBool(), true);
  EXPECT_EQ(model->data(idx(*model, 2), PlacesModel::OriginRole).value<Origin>(), Origin::Bookmark);
  EXPECT_EQ(model->data(idx(*model, 3), PlacesModel::StartsBookmarksRole).toBool(), false);
  EXPECT_EQ(model->data(idx(*model, 3), PlacesModel::OriginRole).value<Origin>(), Origin::Bookmark);
}

TEST(PlacesModel, DuplicateXdgEntriesAreDroppedSilentlyFirstWins) {
  ModelFixture fixture;
  ASSERT_TRUE(fixture.valid());
  QDir(fixture.home.path()).mkdir("Stuff");
  fixture.writeUserDirs("XDG_DESKTOP_DIR=\"$HOME/Stuff\"\nXDG_DOCUMENTS_DIR=\"$HOME/Stuff\"\n");
  const auto model = fixture.build();
  ASSERT_EQ(model->rowCount(), 3);  // Home + Desktop only
  EXPECT_EQ(model->data(idx(*model, 1), PlacesModel::NameRole).toString(), "Desktop");
  EXPECT_TRUE(fixture.warnings->messages.isEmpty());
}

TEST(PlacesModel, BookmarkDuplicatingXdgIsDroppedWithOneWarning) {
  ModelFixture fixture;
  ASSERT_TRUE(fixture.valid());
  QDir(fixture.home.path()).mkdir("Downloads");
  fixture.writeUserDirs("XDG_DOWNLOAD_DIR=\"$HOME/Downloads\"\n");
  fixture.writePlaces("version = 1\n[[bookmarks]]\npath = \"" + fixture.home.filePath("Downloads").toUtf8() + "\"\n");
  const auto model = fixture.build();
  ASSERT_EQ(model->rowCount(), 3);  // Home + Downloads (XDG); bookmark dropped
  ASSERT_EQ(fixture.warnings->messages.size(), 1);
  EXPECT_TRUE(fixture.warnings->messages.front().contains("Downloads"));
}

TEST(PlacesModel, BookmarkDuplicatingHomeAndRepeatedBookmarkEachWarnOnce) {
  ModelFixture fixture;
  ASSERT_TRUE(fixture.valid());
  QDir(fixture.home.path()).mkdir("other");
  const auto other = fixture.home.filePath("other").toUtf8();
  fixture.writePlaces("version = 1\n[[bookmarks]]\npath = \"" + fixture.home.path().toUtf8() +
                      "\"\n[[bookmarks]]\npath = \"" + other + "\"\n[[bookmarks]]\npath = \"" + other + "\"\n");
  const auto model = fixture.build();
  ASSERT_EQ(model->rowCount(), 3);  // Home + first "other" bookmark
  ASSERT_EQ(fixture.warnings->messages.size(), 2);
  EXPECT_TRUE(fixture.warnings->messages[0].contains("Home"));
  EXPECT_TRUE(fixture.warnings->messages[1].contains("earlier bookmark"));
}

TEST(PlacesModel, NamesAreNotDeduplicated) {
  ModelFixture fixture;
  ASSERT_TRUE(fixture.valid());
  QDir(fixture.home.path()).mkdir("a");
  QDir(fixture.home.path()).mkdir("b");
  fixture.writePlaces("version = 1\n[[bookmarks]]\npath = \"" + fixture.home.filePath("a").toUtf8() +
                      "\"\nname = \"Same\"\n[[bookmarks]]\npath = \"" + fixture.home.filePath("b").toUtf8() +
                      "\"\nname = \"Same\"\n");
  const auto model = fixture.build();
  ASSERT_EQ(model->rowCount(), 4);
  EXPECT_EQ(model->data(idx(*model, 1), PlacesModel::NameRole).toString(), "Same");
  EXPECT_EQ(model->data(idx(*model, 2), PlacesModel::NameRole).toString(), "Same");
}

TEST(PlacesModel, SymlinkAndTargetBothRetainedNoCanonicalisation) {
  ModelFixture fixture;
  ASSERT_TRUE(fixture.valid());
  const auto target = fixture.home.filePath("target");
  QDir(fixture.home.path()).mkdir("target");
  const auto link = fixture.home.filePath("link");
  ASSERT_TRUE(QFile::link(target, link));
  fixture.writePlaces("version = 1\n[[bookmarks]]\npath = \"" + target.toUtf8() + "\"\n[[bookmarks]]\npath = \"" +
                      link.toUtf8() + "\"\n");
  const auto model = fixture.build();
  ASSERT_EQ(model->rowCount(), 4);
  EXPECT_EQ(model->data(idx(*model, 1), PlacesModel::PathRole).toString(), target);
  EXPECT_EQ(model->data(idx(*model, 2), PlacesModel::PathRole).toString(), link);
}

TEST(PlacesModel, RolesRowCountAndOriginValues) {
  ModelFixture fixture;
  ASSERT_TRUE(fixture.valid());
  QDir(fixture.home.path()).mkdir("Desktop");
  fixture.writeUserDirs("XDG_DESKTOP_DIR=\"$HOME/Desktop\"\n");
  QDir(fixture.home.path()).mkdir("bm");
  fixture.writePlaces("version = 1\n[[bookmarks]]\npath = \"" + fixture.home.filePath("bm").toUtf8() + "\"\n");
  const auto model = fixture.build();
  const auto roles = model->roleNames();
  EXPECT_EQ(roles.value(PlacesModel::NameRole), "name");
  EXPECT_EQ(roles.value(PlacesModel::PathRole), "path");
  EXPECT_EQ(roles.value(PlacesModel::IconNameRole), "iconName");
  EXPECT_EQ(roles.value(PlacesModel::OriginRole), "origin");
  EXPECT_EQ(roles.value(PlacesModel::StatusRole), "status");
  EXPECT_EQ(roles.value(PlacesModel::StartsBookmarksRole), "startsBookmarks");
  ASSERT_EQ(model->rowCount(), 4);
  EXPECT_EQ(model->data(idx(*model, 0), PlacesModel::OriginRole).value<Origin>(), Origin::Home);
  EXPECT_EQ(model->data(idx(*model, 1), PlacesModel::OriginRole).value<Origin>(), Origin::XdgUserDirectory);
  EXPECT_EQ(model->data(idx(*model, 2), PlacesModel::OriginRole).value<Origin>(), Origin::Bookmark);
}

TEST(PlacesModel, XdgNonDirectoryIsRemovedBookmarkNonDirectoryStaysUnavailable) {
  ModelFixture fixture;
  ASSERT_TRUE(fixture.valid());
  fixture.writeUserDirs("XDG_DESKTOP_DIR=\"$HOME/missing-desktop\"\n");
  fixture.writePlaces("version = 1\n[[bookmarks]]\npath = \"" + fixture.home.filePath("missing-bm").toUtf8() + "\"\n");
  fixture.checker->default_result = false;                 // nothing exists in this fixture
  fixture.checker->overrides[fixture.home.path()] = true;  // Home still resolves independently below
  const auto model = fixture.build();
  ASSERT_TRUE(QTest::qWaitFor([&] { return model->rowCount() == 3; }));  // Home + bookmark; XDG removed
  EXPECT_EQ(model->data(idx(*model, 0), PlacesModel::OriginRole).value<Origin>(), Origin::Home);
  EXPECT_EQ(model->data(idx(*model, 1), PlacesModel::OriginRole).value<Origin>(), Origin::Bookmark);
  ASSERT_TRUE(QTest::qWaitFor(
      [&] { return model->data(idx(*model, 1), PlacesModel::StatusRole).value<Status>() == Status::Unavailable; }));
}

TEST(PlacesModel, HomeBecomesAvailableEvenWhenItsOwnCheckReturnsFalse) {
  ModelFixture fixture;
  ASSERT_TRUE(fixture.valid());
  fixture.checker->default_result = false;
  const auto model = fixture.build();
  ASSERT_TRUE(QTest::qWaitFor(
      [&] { return model->data(idx(*model, 0), PlacesModel::StatusRole).value<Status>() == Status::Available; }));
  ASSERT_EQ(model->rowCount(), 2);  // never removed
}

TEST(PlacesModel, ChecksRunOffTheGuiThread) {
  ModelFixture fixture;
  ASSERT_TRUE(fixture.valid());
  const auto model = fixture.build();
  ASSERT_TRUE(QTest::qWaitFor([&] { return !fixture.checker->paths().empty(); }));
  for (auto* thread : fixture.checker->threads()) {
    EXPECT_NE(thread, QThread::currentThread());
  }
}

TEST(PlacesModel, HungCheckDoesNotBlockOtherChecksOrConstruction) {
  ModelFixture fixture;
  ASSERT_TRUE(fixture.valid());
  QDir(fixture.home.path()).mkdir("bm");
  fixture.writePlaces("version = 1\n[[bookmarks]]\npath = \"" + fixture.home.filePath("bm").toUtf8() + "\"\n");
  const auto gate = std::make_shared<QSemaphore>();
  fixture.checker->gates[fixture.home.path()] = gate;  // Home's check hangs
  const auto model = fixture.build();                  // must return immediately despite the gated Home check
  ASSERT_TRUE(QTest::qWaitFor(
      [&] { return model->data(idx(*model, 1), PlacesModel::StatusRole).value<Status>() != Status::Checking; }));
  EXPECT_EQ(model->data(idx(*model, 0), PlacesModel::StatusRole).value<Status>(), Status::Checking);
  gate->release();
  ASSERT_TRUE(QTest::qWaitFor(
      [&] { return model->data(idx(*model, 0), PlacesModel::StatusRole).value<Status>() == Status::Available; }));
}

TEST(PlacesModel, GuiThreadKeepsRunningWhileChecksAreGated) {
  ModelFixture fixture;
  ASSERT_TRUE(fixture.valid());
  const auto gate = std::make_shared<QSemaphore>();
  fixture.checker->gates[fixture.home.path()] = gate;
  const auto model = fixture.build();
  ASSERT_EQ(model->rowCount(), 2);  // constructor already returned
  int ticks = 0;
  QTimer timer;
  timer.setInterval(5);
  QObject::connect(&timer, &QTimer::timeout, [&] { ++ticks; });
  timer.start();
  QTest::qWait(60);
  EXPECT_GT(ticks, 0);
  gate->release();
}

TEST(PlacesModel, FailedXdgCheckEmitsExactlyOneRowsRemoved) {
  ModelFixture fixture;
  ASSERT_TRUE(fixture.valid());
  fixture.writeUserDirs("XDG_DESKTOP_DIR=\"$HOME/missing\"\n");
  fixture.checker->overrides[fixture.home.filePath("missing")] = false;
  const auto model = fixture.build();
  QSignalSpy removedSpy(model.get(), &QAbstractItemModel::rowsRemoved);
  ASSERT_TRUE(QTest::qWaitFor([&] { return model->rowCount() == 2; }));
  EXPECT_EQ(removedSpy.count(), 1);
}

TEST(PlacesModel, FailedBookmarkCheckEmitsExactlyOneDataChangedToUnavailable) {
  ModelFixture fixture;
  ASSERT_TRUE(fixture.valid());
  fixture.writePlaces("version = 1\n[[bookmarks]]\npath = \"" + fixture.home.filePath("missing-bm").toUtf8() + "\"\n");
  const auto gate = std::make_shared<QSemaphore>();
  fixture.checker->gates[fixture.home.filePath("missing-bm")] = gate;  // hold the bookmark's own check
  fixture.checker->overrides[fixture.home.filePath("missing-bm")] = false;
  const auto model = fixture.build();
  // Let Home's independent check settle first, so only the bookmark's own transition is spied on.
  ASSERT_TRUE(QTest::qWaitFor(
      [&] { return model->data(idx(*model, 0), PlacesModel::StatusRole).value<Status>() == Status::Available; }));
  QSignalSpy changedSpy(model.get(), &QAbstractItemModel::dataChanged);
  gate->release();
  ASSERT_TRUE(QTest::qWaitFor(
      [&] { return model->data(idx(*model, 1), PlacesModel::StatusRole).value<Status>() == Status::Unavailable; }));
  EXPECT_EQ(changedSpy.count(), 1);
}

TEST(PlacesModel, DestroyingModelWithGatedCheckThenReleasingCausesNoCrashOrDelivery) {
  ModelFixture fixture;
  ASSERT_TRUE(fixture.valid());
  const auto gate = std::make_shared<QSemaphore>();
  fixture.checker->gates[fixture.home.path()] = gate;
  {
    const auto model = fixture.build();
    ASSERT_TRUE(QTest::qWaitFor([&] { return !fixture.checker->paths().empty(); }));
  }  // model destroyed while its check is still gated
  gate->release();
  QTest::qWait(50);  // give the detached thread a chance to (not) deliver; no crash means pass
  SUCCEED();
}

TEST(PlacesModel, RecheckBookmarkReturnsIdForBookmarkAndZeroOtherwise) {
  ModelFixture fixture;
  ASSERT_TRUE(fixture.valid());
  QDir(fixture.home.path()).mkdir("bm");
  fixture.writeUserDirs("XDG_DESKTOP_DIR=\"$HOME/Desktop\"\n");
  fixture.writePlaces("version = 1\n[[bookmarks]]\npath = \"" + fixture.home.filePath("bm").toUtf8() + "\"\n");
  const auto model = fixture.build();
  EXPECT_EQ(model->recheckBookmark(0), 0U);   // Home
  EXPECT_EQ(model->recheckBookmark(1), 0U);   // XDG
  EXPECT_NE(model->recheckBookmark(2), 0U);   // Bookmark
  EXPECT_EQ(model->recheckBookmark(99), 0U);  // out of range
}

TEST(PlacesModel, AvailableBookmarkStaysAvailableUntilRecheckedThenBecomesUnavailable) {
  ModelFixture fixture;
  ASSERT_TRUE(fixture.valid());
  QDir(fixture.home.path()).mkdir("bm");
  fixture.writePlaces("version = 1\n[[bookmarks]]\npath = \"" + fixture.home.filePath("bm").toUtf8() + "\"\n");
  const auto model = fixture.build();
  ASSERT_TRUE(QTest::qWaitFor(
      [&] { return model->data(idx(*model, 1), PlacesModel::StatusRole).value<Status>() == Status::Available; }));
  fixture.checker->overrides[fixture.home.filePath("bm")] = false;
  model->recheckBookmark(1);
  ASSERT_TRUE(QTest::qWaitFor(
      [&] { return model->data(idx(*model, 1), PlacesModel::StatusRole).value<Status>() == Status::Unavailable; }));
}

TEST(PlacesModel, TwoRapidRechecksEmitBookmarkRecheckResolvedOnceWithFreshestResult) {
  ModelFixture fixture;
  ASSERT_TRUE(fixture.valid());
  QDir(fixture.home.path()).mkdir("bm");
  fixture.writePlaces("version = 1\n[[bookmarks]]\npath = \"" + fixture.home.filePath("bm").toUtf8() + "\"\n");
  const auto model = fixture.build();
  ASSERT_TRUE(QTest::qWaitFor(
      [&] { return model->data(idx(*model, 1), PlacesModel::StatusRole).value<Status>() != Status::Checking; }));
  const auto gate = std::make_shared<QSemaphore>();
  fixture.checker->gates[fixture.home.filePath("bm")] = gate;
  QSignalSpy resolvedSpy(model.get(), &PlacesModel::bookmarkRecheckResolved);
  model->recheckBookmark(1);  // gated: superseded before it resolves
  QTest::qWait(20);
  fixture.checker->gates.remove(fixture.home.filePath("bm"));
  const auto secondId = model->recheckBookmark(1);
  gate->release();  // let the first, now-superseded check proceed too
  ASSERT_TRUE(QTest::qWaitFor([&] { return resolvedSpy.count() >= 1; }));
  QTest::qWait(30);  // give any (unwanted) second delivery a chance to arrive
  EXPECT_EQ(resolvedSpy.count(), 1);
  EXPECT_EQ(resolvedSpy.constFirst().at(0).value<quint64>(), secondId);
}

TEST(PlacesModel, StartupResultCannotOverwriteCompletedBookmarkRecheck) {
  for (const bool available : {false, true}) {
    ModelFixture fixture;
    ASSERT_TRUE(fixture.valid());
    fixture.writePlaces("version = 1\n[[bookmarks]]\npath = \"/bookmark\"\n");
    fixture.checker->default_result = available;
    const auto model = fixture.build();
    ASSERT_TRUE(QTest::qWaitFor(
        [&] { return model->data(idx(*model, 1), PlacesModel::StatusRole).value<Status>() != Status::Checking; }));
    QSignalSpy resolved(model.get(), &PlacesModel::bookmarkRecheckResolved);
    model->recheckBookmark(1);
    ASSERT_TRUE(QTest::qWaitFor([&] { return resolved.count() == 1; }));
    QSignalSpy changed(model.get(), &QAbstractItemModel::dataChanged);
    // Deterministically deliver an older startup observation after the activation result.
    PlacesModelTestAccess::deliverStartupResult(*model, 1, !available);
    EXPECT_EQ(model->data(idx(*model, 1), PlacesModel::StatusRole).value<Status>(),
              available ? Status::Available : Status::Unavailable);
    EXPECT_EQ(changed.count(), 0);
    EXPECT_EQ(resolved.count(), 1);
  }
}

TEST(PlacesModel, RecheckBookmarkIdStaysCorrectAfterEarlierXdgRowRemoved) {
  ModelFixture fixture;
  ASSERT_TRUE(fixture.valid());
  fixture.writeUserDirs("XDG_DESKTOP_DIR=\"$HOME/missing\"\n");
  fixture.checker->overrides[fixture.home.filePath("missing")] = false;
  QDir(fixture.home.path()).mkdir("bm");
  fixture.writePlaces("version = 1\n[[bookmarks]]\npath = \"" + fixture.home.filePath("bm").toUtf8() + "\"\n");
  const auto model = fixture.build();
  ASSERT_TRUE(QTest::qWaitFor([&] { return model->rowCount() == 3; }));  // XDG row removed
  const auto placeId = model->recheckBookmark(1);
  EXPECT_NE(placeId, 0U);
  QSignalSpy resolvedSpy(model.get(), &PlacesModel::bookmarkRecheckResolved);
  ASSERT_TRUE(QTest::qWaitFor([&] { return resolvedSpy.count() >= 1; }));
  EXPECT_EQ(resolvedSpy.constFirst().at(0).value<quint64>(), placeId);
}

TEST(PlacesModel, NoWarningsDuringAvailabilityChecksOrRechecks) {
  ModelFixture fixture;
  ASSERT_TRUE(fixture.valid());
  QDir(fixture.home.path()).mkdir("other");
  const auto other = fixture.home.filePath("other").toUtf8();
  QDir(fixture.home.path()).mkdir("bm");
  fixture.writePlaces("version = 1\n[[bookmarks]]\npath = \"" + other + "\"\n[[bookmarks]]\npath = \"" + other +
                      "\"\n[[bookmarks]]\npath = \"" + fixture.home.filePath("bm").toUtf8() + "\"\n");
  const auto model = fixture.build();
  ASSERT_TRUE(QTest::qWaitFor(
      [&] { return model->data(idx(*model, 2), PlacesModel::StatusRole).value<Status>() != Status::Checking; }));
  const auto countAfterConstruction = fixture.warnings->messages.size();
  EXPECT_EQ(countAfterConstruction, 1);  // the one duplicate-bookmark warning
  model->recheckBookmark(2);
  QTest::qWait(30);
  model->recheckBookmark(2);
  QTest::qWait(30);
  EXPECT_EQ(fixture.warnings->messages.size(), countAfterConstruction);
}

namespace {
using Operation = BookmarkEditor::Action;
bool idle(BookmarkEditor* editor) {
  return QTest::qWaitFor([editor] { return !editor->busy(); });
}
}  // namespace

TEST(BookmarkEditing, AtomicCreationValidationAndRemoval) {
  ModelFixture fixture;
  const auto model = fixture.build();
  auto* editor = model->bookmarks();
  QSignalSpy failures(editor, &BookmarkEditor::failed);
  EXPECT_FALSE(QFile::exists(fixture.placesPath()));
  ASSERT_TRUE(editor->begin(editor->generation(), {}, Operation::Add, {}));
  EXPECT_FALSE(editor->submit("relative", {}).isEmpty());
  EXPECT_FALSE(editor->submit(fixture.home.path(), {}).isEmpty());
  EXPECT_FALSE(QFile::exists(fixture.placesPath()));
  const auto target = fixture.home.filePath("missing");
  ASSERT_TRUE(editor->submit(target, "My folder").isEmpty());
  ASSERT_TRUE(idle(editor));
  ASSERT_EQ(failures.count(), 0);
  ASSERT_EQ(model->rowCount(), 3);
  EXPECT_EQ(model->index(1).data(PlacesModel::NameRole).toString(), "My folder");
  ASSERT_TRUE(editor->begin(editor->generation(), {}, Operation::Add, {}));
  EXPECT_FALSE(editor->submit(target + "/../missing", {}).isEmpty());
  editor->cancel();
  ASSERT_TRUE(editor->begin(editor->generation(), target, Operation::Rename, {}));
  ASSERT_TRUE(editor->submit(target, {}).isEmpty());
  ASSERT_TRUE(idle(editor));
  EXPECT_EQ(model->index(1).data(PlacesModel::NameRole).toString(), "missing");
  ASSERT_TRUE(editor->begin(editor->generation(), target, Operation::Remove, {}));
  ASSERT_TRUE(idle(editor));
  EXPECT_EQ(model->rowCount(), 2);
  auto state = BookmarkStore::load(fixture.placesPath());
  EXPECT_TRUE(state.valid);
  EXPECT_TRUE(state.document.revision.exists);
  EXPECT_EQ(state.count, 0);
}

TEST(BookmarkEditing, HiddenRowsAndStaleGenerations) {
  ModelFixture fixture;
  fixture.writePlaces(
      "version=1\n[[bookmarks]]\npath=42\n[[bookmarks]]\npath='/one'\nunknown=true\n[[bookmarks]]\npath='/one' # "
      "duplicate\n[[bookmarks]]\npath='/two'\n");
  const auto model = fixture.build();
  auto* editor = model->bookmarks();
  const auto generation = editor->generation();
  EXPECT_FALSE(editor->begin(generation, "/one", Operation::MoveUp, {}));
  ASSERT_TRUE(editor->begin(generation, "/two", Operation::Rename, {}));
  ASSERT_TRUE(editor->submit("/two", "Two").isEmpty());
  ASSERT_TRUE(idle(editor));
  EXPECT_FALSE(editor->begin(generation, "/two", Operation::Remove, {}));
  ASSERT_TRUE(editor->begin(editor->generation(), "/two", Operation::MoveUp, {}));
  ASSERT_TRUE(idle(editor));
  EXPECT_EQ(model->index(1).data(PlacesModel::NameRole).toString(), "Two");
  const auto state = BookmarkStore::load(fixture.placesPath());
  EXPECT_EQ(state.count, 4);
  EXPECT_TRUE(state.document.revision.bytes.contains("path=42"));
  EXPECT_TRUE(state.document.revision.bytes.contains("# duplicate"));
  EXPECT_TRUE(state.document.revision.bytes.contains("unknown=true"));
}

TEST(BookmarkEditing, WatcherRecoversInvalidDeletionAndOversize) {
  ModelFixture fixture;
  const auto model = fixture.build();
  auto* editor = model->bookmarks();
  fixture.writePlaces("version=1\nbookmarks=[{path='/a'}]\n");
  ASSERT_TRUE(QTest::qWaitFor([&] { return model->rowCount() == 3; }));
  fixture.writePlaces("version=2\n");
  ASSERT_TRUE(QTest::qWaitFor([&] { return !editor->problem().isEmpty(); }));
  EXPECT_EQ(model->rowCount(), 3);
  EXPECT_FALSE(editor->begin(editor->generation(), "/a", Operation::Remove, {}));
  ASSERT_TRUE(QFile::remove(fixture.placesPath()));
  ASSERT_TRUE(QTest::qWaitFor([&] { return model->rowCount() == 2; }));
  fixture.writePlaces("version=1\n[[bookmarks]]\npath='/b'\n#" + QByteArray(66000, 'x'));
  ASSERT_TRUE(QTest::qWaitFor([&] { return model->rowCount() == 3; }));
  EXPECT_TRUE(editor->problem().contains("64"));
  EXPECT_FALSE(editor->begin(editor->generation(), "/b", Operation::Remove, {}));
  fixture.writePlaces("version=1\n[[bookmarks]]\npath='/c'\n");
  ASSERT_TRUE(QTest::qWaitFor([&] { return editor->problem().isEmpty(); }));
  EXPECT_EQ(model->index(1).data(PlacesModel::PathRole).toString(), "/c");
}

TEST(BookmarkEditing, TwoWritersRequireRepeatedReview) {
  ModelFixture fixture;
  fixture.writePlaces("version=1\n[[bookmarks]]\npath='/a'\n");
  const auto first = fixture.build();
  const auto second = fixture.build();
  auto* one = first->bookmarks();
  auto* two = second->bookmarks();
  QSignalSpy conflicts(two, &BookmarkEditor::conflict);
  ASSERT_TRUE(one->begin(one->generation(), "/a", Operation::Rename, {}));
  ASSERT_TRUE(two->begin(two->generation(), "/a", Operation::Rename, {}));
  ASSERT_TRUE(one->submit("/a", "First").isEmpty());
  ASSERT_TRUE(idle(one));
  ASSERT_TRUE(two->submit("/a", "Second").isEmpty());
  ASSERT_TRUE(QTest::qWaitFor([&] { return conflicts.count() == 1; }));
  fixture.writePlaces("version=1\nother=17\n[[bookmarks]]\npath='/third'\n");
  two->keepMine();
  ASSERT_TRUE(QTest::qWaitFor([&] { return conflicts.count() == 2; }));
  two->keepMine();
  ASSERT_TRUE(idle(two));
  ASSERT_TRUE(QTest::qWaitFor([&] { return first->index(1).data(PlacesModel::NameRole).toString() == "Second"; }));
  EXPECT_TRUE(BookmarkStore::load(fixture.placesPath()).document.revision.bytes.contains("other=17"));
}

TEST(BookmarkEditing, StaleCheckAndFailedSaveKeepCommittedDestination) {
  ModelFixture fixture;
  fixture.writePlaces("version=1\n[[bookmarks]]\npath='/old'\n");
  const auto gate = std::make_shared<QSemaphore>();
  fixture.checker->gates["/old"] = gate;
  const auto release = qScopeGuard([&] { gate->release(2); });
  const auto model = fixture.build();
  auto* editor = model->bookmarks();
  QSignalSpy resolved(model.get(), &PlacesModel::bookmarkRecheckResolved);
  QSignalSpy failed(editor, &BookmarkEditor::failed);
  const auto placeId = model->recheckBookmark(1);
  ASSERT_NE(placeId, 0U);
  ASSERT_TRUE(editor->begin(editor->generation(), "/old", Operation::Edit, {}));
  fixture.writePlaces("version=1\nother='keep'\n[[bookmarks]]\npath='/old' # keep\n");
  const auto lock = fixture.placesPath() + ".lock";
  ASSERT_TRUE(QDir().mkdir(lock));
  ASSERT_TRUE(editor->submit("/new", {}).isEmpty());
  ASSERT_TRUE(QTest::qWaitFor([&] { return failed.count() == 1; }));
  EXPECT_EQ(model->index(1).data(PlacesModel::PathRole).toString(), "/old");
  ASSERT_TRUE(QDir().rmdir(lock));
  editor->retry();
  ASSERT_TRUE(idle(editor));
  EXPECT_EQ(model->index(1).data(PlacesModel::PathRole).toString(), "/new");
  PlacesModelTestAccess::deliverObsolete(*model, placeId);
  EXPECT_TRUE(resolved.isEmpty());
  const auto saved = BookmarkStore::load(fixture.placesPath());
  EXPECT_TRUE(saved.document.revision.bytes.contains("other='keep'"));
  EXPECT_TRUE(saved.document.revision.bytes.contains("# keep"));
}

TEST(BookmarkEditing, AtomicReplacementAndDeletionDuringDraft) {
  ModelFixture fixture;
  fixture.writePlaces("version=1\n[[bookmarks]]\npath='/a'\n");
  const auto model = fixture.build();
  auto* editor = model->bookmarks();
  QSaveFile external(fixture.placesPath());
  ASSERT_TRUE(external.open(QIODevice::WriteOnly));
  ASSERT_GT(external.write("version=1\n[[bookmarks]]\npath='/changed'\n"), 0);
  ASSERT_TRUE(external.commit());
  ASSERT_TRUE(QTest::qWaitFor([&] { return model->index(1).data(PlacesModel::PathRole).toString() == "/changed"; }));
  ASSERT_TRUE(editor->begin(editor->generation(), "/changed", Operation::Edit, {}));
  QSignalSpy conflicts(editor, &BookmarkEditor::conflict);
  ASSERT_TRUE(QFile::remove(fixture.placesPath()));
  ASSERT_TRUE(editor->submit("/new", {}).isEmpty());
  ASSERT_TRUE(QTest::qWaitFor([&] { return conflicts.count() == 1; }));
  EXPECT_FALSE(QFile::exists(fixture.placesPath()));
  editor->keepMine();
  ASSERT_TRUE(idle(editor));
  auto state = BookmarkStore::load(fixture.placesPath());
  ASSERT_TRUE(state.valid);
  ASSERT_EQ(state.entries.size(), 1U);
  EXPECT_EQ(state.entries.front().path, "/new");
}

TEST(BookmarkEditing, DeletionOfVersionOnlyDocumentDuringFirstAddition) {
  ModelFixture fixture;
  fixture.writePlaces("version=1\n");
  const auto model = fixture.build();
  auto* editor = model->bookmarks();
  ASSERT_TRUE(editor->begin(editor->generation(), {}, Operation::Add, {}));
  ASSERT_TRUE(QFile::remove(fixture.placesPath()));
  ASSERT_TRUE(editor->submit("/new", {}).isEmpty());
  ASSERT_TRUE(idle(editor));
  const auto saved = BookmarkStore::load(fixture.placesPath());
  ASSERT_TRUE(saved.valid);
  ASSERT_EQ(saved.entries.size(), 1U);
  EXPECT_EQ(saved.entries.front().path, "/new");
}
