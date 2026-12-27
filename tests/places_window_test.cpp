#include "directory_controller.h"
#include "directory_fixtures.h"
#include "engine_setup.h"
#include "icon_theme_fixtures.h"
#include "native_operation_path.h"
#include "storage_fixtures.h"
#include "trash_service.h"

#include <QDirIterator>
#include <QFile>
#include <QIcon>
#include <QKeyEvent>
#include <QLocale>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlExpression>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QTest>

#include <HolonightFileBrowser/native_path.h>
#include <StorageBackend.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <span>
#include <tuple>

using files_test::findPlaceRow;

namespace {
// Without a seeded XDG_CONFIG_HOME the sidebar is built from whatever ~/.config/user-dirs.dirs the
// machine happens to have -- a desktop has a full set, a freshly created CI account has no file at
// all and so gets Home alone. Tests that move between rows or need the list to overflow must seed
// their own; declare one before the PlacesWindow it applies to, so the guards outlive the model.
struct SeededUserDirs {
  QTemporaryDir config_home{files_test::fixturePattern("places-window-config")};
  QTemporaryDir data_home{files_test::fixturePattern("places-window-data")};
  files_test::ScopedXdgConfigHome config_guard;
  files_test::ScopedXdgDataHome data_guard;
  explicit SeededUserDirs(int count) : config_guard(seed(count)), data_guard(data_home.path()) {}
  // All nine keys PlacesModel recognizes, in its display order.
  static constexpr std::array<const char*, 9> kKeys{
      "DESKTOP", "DOCUMENTS", "DOWNLOAD", "PICTURES", "MUSIC", "VIDEOS", "PROJECTS", "TEMPLATES", "PUBLICSHARE",
  };
  // Writes the seeded user-dirs.dirs and returns the config home it lives in.
  [[nodiscard]] QString seed(int count) const {
    QByteArray contents;
    for (const char* key : std::span(kKeys).first(static_cast<std::size_t>(count))) {
      const auto path = data_home.filePath(QString::fromLatin1(key).toLower());
      QDir().mkpath(path);  // real directories, so the availability check reports them available
      contents += "XDG_" + QByteArray(key) + "_DIR=\"" + path.toUtf8() + "\"\n";
    }
    files_test::writeFile(config_home, "user-dirs.dirs", contents);
    QDir().mkpath(config_home.filePath("holonight"));
    files_test::writeFile(config_home, "holonight/config.toml", "[input]\nnavigation = 'vim-navigation'\n");
    return config_home.path();
  }
};

struct PlacesWindow {
  PlacesWindow() : controller(&storage, nullptr, probe) { initializeFilesEngine(engine); }
  QTemporaryDir dir{files_test::fixturePattern("places-window")};
  files_test::FakeStorage storage_backend;
  HoloNight::System::StorageController storage{&storage_backend};
  std::shared_ptr<files_test::FakeCapacityProbe> probe = std::make_shared<files_test::FakeCapacityProbe>();
  DirectoryController controller;
  QQmlApplicationEngine engine;
  QQuickWindow* window = nullptr;
  QQuickItem* places = nullptr;
  QQuickItem* sidebar = nullptr;  // The one Flickable holding Places and Devices; owns keyboard focus.
  QQuickItem* listing = nullptr;
  bool start() {
    files_test::writeFile(dir, "file.txt");
    QDir().mkdir(dir.filePath("target"));
    engine.setInitialProperties({{"controller", QVariant::fromValue(&controller)}});
    engine.loadFromModule("HolonightFiles", "Main");
    if (engine.rootObjects().isEmpty()) {
      return false;
    }
    window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    if (window == nullptr) {
      return false;
    }
    window->requestActivate();
    if (!QTest::qWaitForWindowActive(window)) {
      return false;
    }
    places = window->findChild<QQuickItem*>("placesListView");
    sidebar = window->findChild<QQuickItem*>("sidebarPanel");
    listing = window->findChild<QQuickItem*>("directoryListView");
    controller.open(dir.path());
    return places != nullptr && sidebar != nullptr && listing != nullptr &&
           QTest::qWaitFor([&] { return !controller.scanning() && row() != nullptr; });
  }
  [[nodiscard]] QQuickItem* row() const { return places->property("currentItem").value<QQuickItem*>(); }
  [[nodiscard]] QQuickItem* button() const { return row()->findChild<QQuickItem*>("placeDelegate"); }
  void target() const { row()->setProperty("path", dir.filePath("target")); }
  void click() const {
    const auto point = button()->mapToScene(QPointF(button()->width() / 2, button()->height() / 2)).toPoint();
    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, point);
  }
};
}  // namespace

TEST(PlacesWindow, KeyboardMouseHistorySelectionAndFocus) {
  const SeededUserDirs seeded(1);  // Home plus one row, so Down/Up have somewhere to go.
  PlacesWindow view;
  ASSERT_TRUE(view.start());
  ASSERT_EQ(view.controller.places()->rowCount(), 3);
  view.target();
  EXPECT_FALSE(view.button()->property("highlighted").toBool());
  EXPECT_FALSE(view.button()->property("selected").toBool());
  // Reach the sidebar using actual Tab traversal from the focused listing.
  for (int i = 0; i < 20 && !view.sidebar->hasActiveFocus(); ++i) {
    QTest::keyClick(view.window, Qt::Key_Tab);
  }
  ASSERT_TRUE(view.sidebar->hasActiveFocus());
  QTest::keyClick(view.window, Qt::Key_Down);
  EXPECT_EQ(view.places->property("currentIndex").toInt(), 1);
  QTest::keyClick(view.window, Qt::Key_Up);
  EXPECT_EQ(view.places->property("currentIndex").toInt(), 0);
  QTest::keyClick(view.window, Qt::Key_Return);
  ASSERT_TRUE(QTest::qWaitFor([&] { return !view.controller.scanning(); }));
  EXPECT_EQ(view.controller.currentPath(), view.dir.filePath("target"));
  EXPECT_TRUE(view.button()->property("highlighted").toBool());
  EXPECT_TRUE(view.listing->hasActiveFocus());
  view.controller.goBack();
  ASSERT_TRUE(QTest::qWaitFor([&] { return !view.controller.scanning(); }));
  EXPECT_EQ(view.controller.currentPath(), view.dir.path());
  view.sidebar->forceActiveFocus();
  QTest::keyClick(view.window, Qt::Key_Space);
  EXPECT_EQ(view.controller.currentPath(), view.dir.filePath("target"));
  view.controller.goBack();
  ASSERT_TRUE(QTest::qWaitFor([&] { return !view.controller.scanning(); }));
  view.click();
  EXPECT_EQ(view.controller.currentPath(), view.dir.filePath("target"));
  EXPECT_TRUE(view.listing->hasActiveFocus());
}

TEST(PlacesWindow, GuardsBlockActivation) {
  PlacesWindow view;
  ASSERT_TRUE(view.start());
  view.target();
  for (const auto* key : {"v", "/", "a"}) {
    view.controller.handleKey(key);
    EXPECT_FALSE(view.places->isEnabled()) << key;
    view.click();
    EXPECT_EQ(view.controller.currentPath(), view.dir.path());
    QTest::keyClick(view.window, Qt::Key_Escape);
  }
  view.controller.handleKey("D");
  ASSERT_TRUE(view.controller.tasks()->hasPrompt());
  EXPECT_FALSE(view.places->isEnabled());
  view.click();
  EXPECT_EQ(view.controller.currentPath(), view.dir.path());
  QTest::keyClick(view.window, Qt::Key_Escape);
  view.controller.handleKey("j");  // Quick Look needs a previewable file: move from "target/" to file.txt
  ASSERT_TRUE(QTest::qWaitFor([&] { return view.controller.preview()->quickLookEligible(); }, 5000));
  view.controller.handleKey(" ");
  ASSERT_TRUE(view.controller.quickLookOpen());
  EXPECT_FALSE(view.places->isEnabled());
  view.click();
  EXPECT_EQ(view.controller.currentPath(), view.dir.path());
}

TEST(PlacesWindow, FallbackIconsAndShortWindow) {
  const auto theme = QIcon::themeName();
  const auto paths = QIcon::themeSearchPaths();
  const auto fallback = QIcon::fallbackThemeName();
  const auto fallbackPaths = QIcon::fallbackSearchPaths();
  const auto restore = qScopeGuard([&] {
    QIcon::setThemeName(theme);
    QIcon::setThemeSearchPaths(paths);
    QIcon::setFallbackThemeName(fallback);
    QIcon::setFallbackSearchPaths(fallbackPaths);
  });
  QIcon::setThemeName("places-missing-theme");
  QIcon::setThemeSearchPaths({});
  QIcon::setFallbackThemeName("");
  QIcon::setFallbackSearchPaths({});
  const auto kSeeded = static_cast<int>(SeededUserDirs::kKeys.size());
  const SeededUserDirs seeded(kSeeded);  // 10 rows: enough to overflow 220px.
  PlacesWindow view;
  ASSERT_TRUE(view.start());
  ASSERT_EQ(view.controller.places()->rowCount(), kSeeded + 2);
  view.row()->setProperty("iconName", "places-deliberately-unavailable-icon");
  auto* icon = view.button()->findChild<QQuickItem*>("placeFallbackIcon");
  ASSERT_NE(icon, nullptr);
  ASSERT_TRUE(QTest::qWaitFor([&] {
    const auto images = icon->findChildren<QQuickItem*>();
    return icon->isVisible() && !images.isEmpty() && images.first()->property("status").toInt() == 1;
  }));
  EXPECT_FALSE(icon->property("hasError").toBool());
  EXPECT_GT(view.button()->mapToScene(QPointF()).x(), 0);
  view.window->setMinimumHeight(0);
  view.window->resize(800, 220);
  view.sidebar->forceActiveFocus();
  for (int i = 0; i < view.controller.places()->rowCount(); ++i) {
    QTest::keyClick(view.window, Qt::Key_Down);
  }
  ASSERT_TRUE(QTest::qWaitFor([&] {
    const auto top = view.row()->mapToItem(view.sidebar, QPointF()).y();
    return view.sidebar->property("contentY").toReal() > 0 && top >= 0 &&
           top + view.row()->height() <= view.sidebar->height() + 1;
  }));
  EXPECT_EQ(view.places->property("currentIndex").toInt(), view.controller.places()->rowCount() - 1);
  const auto capture = qEnvironmentVariable("FILES_CAPTURE_PREFIX");
  if (!capture.isEmpty()) {
    QTest::qWait(100);
    EXPECT_TRUE(view.window->grabWindow().save(capture + "-places-short.png"));
  }
}

TEST(PlacesWindow, UnavailableBookmarkRendersMutedWithWarningBadgeAndAccessibleDescription) {
  QTemporaryDir configHome(files_test::fixturePattern("places-window-config"));
  QTemporaryDir dataHome(files_test::fixturePattern("places-window-data"));
  ASSERT_TRUE(configHome.isValid() && dataHome.isValid());
  QDir(dataHome.path()).mkpath("holonight/holonight-files");
  const auto missing = dataHome.filePath("missing-bm");
  files_test::writeFile(dataHome, "holonight/holonight-files/places.toml",
                        "version = 1\n[[bookmarks]]\npath = \"" + missing.toUtf8() + "\"\n");
  const files_test::ScopedXdgConfigHome configGuard(configHome.path());
  const files_test::ScopedXdgDataHome dataGuard(dataHome.path());
  PlacesWindow view;
  ASSERT_TRUE(view.start());
  const auto row = findPlaceRow(*view.controller.places(), missing);
  ASSERT_GE(row, 0);
  ASSERT_TRUE(QTest::qWaitFor([&] {
    return view.controller.places()
               ->data(view.controller.places()->index(row), PlacesModel::StatusRole)
               .value<PlacesModel::Status>() == PlacesModel::Status::Unavailable;
  }));
  view.sidebar->forceActiveFocus();
  for (int i = 0; i < row; ++i) {
    QTest::keyClick(view.window, Qt::Key_Down);
  }
  ASSERT_EQ(view.places->property("currentIndex").toInt(), row);
  auto* delegate = view.button();
  ASSERT_NE(delegate, nullptr);
  EXPECT_DOUBLE_EQ(delegate->property("opacity").toDouble(), 0.5);
  const auto accessibleName =
      QQmlProperty(delegate, QStringLiteral("Accessible.name"), qmlContext(delegate)).read().toString();
  EXPECT_EQ(accessibleName, "missing-bm");
  const auto accessibleDescription =
      QQmlProperty(delegate, QStringLiteral("Accessible.description"), qmlContext(delegate)).read().toString();
  EXPECT_TRUE(accessibleDescription.contains("unavailable")) << accessibleDescription.toStdString();
  auto* warningTheme = delegate->findChild<QQuickItem*>("placeWarningThemeIcon");
  auto* warningFallback = delegate->findChild<QQuickItem*>("placeWarningFallbackIcon");
  ASSERT_TRUE(warningTheme != nullptr || warningFallback != nullptr);
  ASSERT_TRUE(QTest::qWaitFor([&] {
    return (warningTheme != nullptr && warningTheme->isVisible()) ||
           (warningFallback != nullptr && warningFallback->isVisible());
  }));
  // Enter activates the bookmark; the directory still doesn't exist, so no navigation happens.
  const auto before = view.controller.currentPath();
  QTest::keyClick(view.window, Qt::Key_Return);
  ASSERT_TRUE(QTest::qWaitFor(
      [&] { return view.controller.statusMessage() == QStringLiteral("Location is currently unavailable"); }));
  EXPECT_EQ(view.controller.currentPath(), before);
}

TEST(PlacesWindow, ExtraSpacingGapPrecedesFirstBookmarkRow) {
  QTemporaryDir configHome(files_test::fixturePattern("places-window-gap-config"));
  QTemporaryDir dataHome(files_test::fixturePattern("places-window-gap-data"));
  ASSERT_TRUE(configHome.isValid() && dataHome.isValid());
  const auto homeDir = QDir::homePath();
  files_test::writeFile(configHome, "user-dirs.dirs", "XDG_DESKTOP_DIR=\"" + homeDir.toUtf8() + "\"\n");
  QDir(dataHome.path()).mkpath("holonight/holonight-files");
  const auto bm1 = dataHome.filePath("bm1");
  const auto bm2 = dataHome.filePath("bm2");
  QDir().mkpath(bm1);
  QDir().mkpath(bm2);
  files_test::writeFile(
      dataHome, "holonight/holonight-files/places.toml",
      "version = 1\n[[bookmarks]]\npath = \"" + bm1.toUtf8() + "\"\n[[bookmarks]]\npath = \"" + bm2.toUtf8() + "\"\n");
  const files_test::ScopedXdgConfigHome configGuard(configHome.path());
  const files_test::ScopedXdgDataHome dataGuard(dataHome.path());
  PlacesWindow view;
  ASSERT_TRUE(view.start());
  // XDG_DESKTOP_DIR resolves to $HOME here, so REQ-F-004 hides it: Home, bm1, bm2 (3 rows).
  ASSERT_TRUE(QTest::qWaitFor([&] { return view.controller.places()->rowCount() == 4; }));
  const auto bm1Row = findPlaceRow(*view.controller.places(), bm1);
  const auto bm2Row = findPlaceRow(*view.controller.places(), bm2);
  ASSERT_EQ(bm1Row, 1);
  ASSERT_EQ(bm2Row, 2);
  const auto itemAt = [&](int index) {
    QQuickItem* found = nullptr;
    QMetaObject::invokeMethod(view.places, "itemAtIndex", Qt::DirectConnection, qReturnArg(found), Q_ARG(int, index));
    return found;
  };
  auto* homeRowItem = itemAt(0);
  auto* bm1RowItem = itemAt(1);
  auto* bm2RowItem = itemAt(2);
  ASSERT_TRUE(homeRowItem != nullptr && bm1RowItem != nullptr && bm2RowItem != nullptr);
  // The extra gap lives inside the (taller) first-bookmark row's own box -- its visible delegate
  // is bottom-anchored -- so it must be measured via each row's actual delegate position, not the
  // row boxes' own y/height (which ListView spaces uniformly regardless of each box's content).
  const auto delegateTop = [&](QQuickItem* rowItem) {
    auto* delegate = rowItem->findChild<QQuickItem*>("placeDelegate");
    return delegate->mapToItem(view.places, QPointF()).y();
  };
  const auto delegateBottom = [&](QQuickItem* rowItem) {
    auto* delegate = rowItem->findChild<QQuickItem*>("placeDelegate");
    return delegate->mapToItem(view.places, QPointF(0, delegate->height())).y();
  };
  const auto gapBeforeBookmarks = delegateTop(bm1RowItem) - delegateBottom(homeRowItem);
  const auto gapBetweenBookmarks = delegateTop(bm2RowItem) - delegateBottom(bm1RowItem);
  const auto extraGap = bm1RowItem->property("extraGap").toReal();
  EXPECT_EQ(extraGap, 4);
  EXPECT_NEAR(gapBeforeBookmarks - gapBetweenBookmarks, extraGap, 1.0);
  auto* trash = itemAt(3);
  ASSERT_NE(trash, nullptr);
  EXPECT_NEAR(delegateTop(trash) - delegateBottom(bm2RowItem), gapBeforeBookmarks, 1.0);
}

TEST(PlacesWindow, NoSeparatorOrBookmarksHeadingExistsInThePanel) {
  PlacesWindow view;
  ASSERT_TRUE(view.start());
  auto* panel = view.places->parentItem();
  ASSERT_NE(panel, nullptr);
  for (auto* child : panel->findChildren<QQuickItem*>()) {
    EXPECT_FALSE(QString::fromUtf8(child->metaObject()->className()).contains("Separator"))
        << child->metaObject()->className();
    const auto text = child->property("text");
    if (text.isValid()) {
      EXPECT_FALSE(text.toString().contains("Bookmarks")) << text.toString().toStdString();
    }
    const auto rawText = child->property("rawText");
    if (rawText.isValid()) {
      EXPECT_FALSE(rawText.toString().contains("Bookmarks")) << rawText.toString().toStdString();
    }
  }
}

TEST(PlacesWindow, MissingPlaceUsesDirectoryError) {
  PlacesWindow view;
  ASSERT_TRUE(view.start());
  view.row()->setProperty("path", view.dir.filePath("missing"));
  view.click();
  ASSERT_TRUE(QTest::qWaitFor([&] { return !view.controller.scanning(); }));
  EXPECT_EQ(view.controller.currentPath(), view.dir.filePath("missing"));
  EXPECT_FALSE(view.controller.directoryError().isEmpty());
  auto* error = view.window->findChild<QQuickItem*>("directoryErrorState");
  ASSERT_NE(error, nullptr);
  EXPECT_TRUE(error->isVisible());
  EXPECT_TRUE(view.button()->property("highlighted").toBool());
}

// ---------------------------------------------------------------------------------------------
// device-actions: sidebar composition, device rows, capacity bar and keyboard (T-008..T-011)
// ---------------------------------------------------------------------------------------------

namespace {
using HoloNight::System::StorageDrive;
using HoloNight::System::StorageOperation;
using HoloNight::System::StorageVolume;

constexpr quint64 kTerabyte = 1000ULL * 1000 * 1000 * 1000;
constexpr quint64 kFree = 345ULL * 1000 * 1000 * 1000;

QQuickItem* itemAtIndex(QQuickItem* list, int index) {
  QQuickItem* found = nullptr;
  QMetaObject::invokeMethod(list, "itemAtIndex", Qt::DirectConnection, qReturnArg(found), Q_ARG(int, index));
  return found;
}
QVariant evaluateIn(QQuickItem* item, const QString& expression) {
  QQmlExpression evaluated(qmlContext(item), item, expression);
  return evaluated.evaluate();
}
// Delivers one key straight to item and reports whether its handlers accepted it.
bool sendKey(QQuickItem* item, int key, const QString& text, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
  QKeyEvent press(QEvent::KeyPress, key, modifiers, text);
  press.setAccepted(false);
  QCoreApplication::sendEvent(item, &press);
  return press.isAccepted();
}
double centreY(QQuickItem* item, QQuickItem* within) {
  return item->mapToItem(within, QPointF(0, item->height() / 2)).y();
}
StorageDrive internalDrive(const QString& driveId) {
  auto record = files_test::storageDrive(driveId, false);
  record.connectionBus.clear();
  record.canPowerOff = false;
  return record;
}
StorageDrive opticalDrive(const QString& driveId, bool media) {
  auto record = files_test::storageDrive(driveId, true, media);
  record.optical = true;
  record.mediaRemovable = true;
  record.canEject = true;
  record.canPowerOff = false;
  return record;
}
StorageVolume mountedVolume(const QString& volumeId, const QString& drive, const QString& mountPoint) {
  auto record = files_test::storageVolume(volumeId, drive);
  record.mountPoints = {mountPoint};
  return record;
}

struct DevicesWindow : PlacesWindow {
  QQuickItem* devices_list = nullptr;
  bool startWith(const QList<StorageDrive>& drives, const QList<StorageVolume>& volumes) {
    storage_backend.drives = drives;
    storage_backend.volumes = volumes;
    storage_backend.publish();
    if (!start()) {
      return false;
    }
    devices_list = window->findChild<QQuickItem*>("devicesListView");
    return devices_list != nullptr && QTest::qWaitFor([&] {
             return devices_list->property("count").toInt() == controller.sidebarDevices()->rowCount();
           });
  }
  [[nodiscard]] QQuickItem* find(const char* name) const { return window->findChild<QQuickItem*>(name); }
  [[nodiscard]] QQuickItem* deviceRow(const QString& targetId) {
    return itemAtIndex(devices_list, controller.sidebarDevices()->findRow(targetId));
  }
  [[nodiscard]] QQuickItem* part(const QString& targetId, const char* name) {
    auto* row = deviceRow(targetId);
    return row != nullptr ? row->findChild<QQuickItem*>(name) : nullptr;
  }
  void setSidebarWidth(int width) const {
    window->setProperty("sidebarWidth", width);
    QTest::qWait(30);
  }
  // Focus the sidebar with the cursor on targetId's device row.
  void focusDevice(const QString& targetId) {
    sidebar->forceActiveFocus();
    controller.sidebarNavigator()->setCursor(SidebarNavigator::Devices, controller.sidebarDevices()->findRow(targetId));
  }
  [[nodiscard]] bool press(int key, const QString& text = {}, Qt::KeyboardModifiers modifiers = Qt::NoModifier) const {
    return sendKey(sidebar, key, text, modifiers);
  }
  void finishLastCall(const QString& errorName = {}) {
    auto result = storage_backend.calls.last();
    result.errorName = errorName;
    emit storage_backend.operationFinished(result);
    QCoreApplication::processEvents();
  }
};
}  // namespace

TEST(PlacesWindow, SelectedPlacePrefersSymbolicAndPreservesOriginalArtwork) {
  QTemporaryDir root;
  ASSERT_TRUE(files_test::writeIconTheme(root, "places", {"user-home", "user-home-symbolic", "folder"}));
  const auto restore = files_test::scopedIconTheme({root.path()}, "places");
  PlacesWindow view;
  ASSERT_TRUE(view.start());
  view.row()->setProperty("path", view.dir.path());
  ASSERT_TRUE(view.button()->property("selected").toBool());
  auto* icon = view.button()->findChild<QQuickItem*>("placeThemeIcon");
  ASSERT_NE(icon, nullptr);
  EXPECT_EQ(icon->property("name").toString(), "user-home-symbolic");
  EXPECT_EQ(icon->property("rendering").toInt(), evaluateIn(icon, "HnIcon.Semantic").toInt());
  EXPECT_EQ(icon->property("resolvedColor"), view.button()->property("contentForeground"));
  view.row()->setProperty("iconName", "folder");
  EXPECT_EQ(icon->property("name").toString(), "folder");
  EXPECT_EQ(icon->property("rendering").toInt(), evaluateIn(icon, "HnIcon.Original").toInt());
  EXPECT_TRUE(icon->isVisible());
}

TEST(PlacesWindow, SidebarIsOneScrollAreaReachingDevices) {
  const SeededUserDirs seeded(static_cast<int>(SeededUserDirs::kKeys.size()));
  DevicesWindow view;
  ASSERT_TRUE(view.startWith({files_test::storageDrive("stick")},
                             {mountedVolume("a", "stick", "/media/a"), files_test::storageVolume("b", "stick")}));
  view.window->setMinimumHeight(0);
  view.window->resize(800, 280);
  auto* container = view.find("sidebarContainer");
  ASSERT_NE(container, nullptr);
  int scrollBars = 0;
  for (auto* child : container->findChildren<QQuickItem*>()) {
    scrollBars += QString::fromUtf8(child->metaObject()->className()).contains("ScrollBar") ? 1 : 0;
  }
  EXPECT_EQ(scrollBars, 1);  // REQ-F-030
  auto* contentItem = view.sidebar->property("contentItem").value<QQuickItem*>();
  ASSERT_NE(contentItem, nullptr);
  EXPECT_TRUE(contentItem->isAncestorOf(view.places));
  EXPECT_TRUE(contentItem->isAncestorOf(view.devices_list));
  ASSERT_TRUE(
      QTest::qWaitFor([&] { return view.sidebar->property("contentHeight").toReal() > view.sidebar->height(); }));
  auto* bar = view.find("sidebarScrollBar");
  ASSERT_NE(bar, nullptr);
  EXPECT_TRUE(bar->isVisible());
  EXPECT_EQ(evaluateIn(bar, "policy === Controls.ScrollBar.AlwaysOn"), true);
  EXPECT_LE(view.devices_list->mapToItem(view.sidebar, QPointF(view.devices_list->width(), 0)).x(), bar->x());
  view.sidebar->setProperty("contentY", view.sidebar->property("contentHeight").toReal() - view.sidebar->height());
  auto* last = view.deviceRow("b");
  ASSERT_NE(last, nullptr);
  const auto top = last->mapToItem(view.sidebar, QPointF()).y();
  EXPECT_GE(top, 0);
  EXPECT_LE(top + last->height(), view.sidebar->height() + 1);
}

TEST(PlacesWindow, SeparatorSitsBetweenPlacesAndDevicesAtEveryWidth) {
  const SeededUserDirs seeded(2);
  DevicesWindow view;
  ASSERT_TRUE(view.startWith({files_test::storageDrive("stick")}, {files_test::storageVolume("usb", "stick")}));
  auto* separator = view.find("sidebarSectionSeparator");
  auto* heading = view.find("devicesHeading");
  ASSERT_TRUE(separator != nullptr && heading != nullptr);
  for (const int width : {220, 400}) {
    view.setSidebarWidth(width);
    auto* lastPlace = itemAtIndex(view.places, view.controller.places()->rowCount() - 1);
    ASSERT_NE(lastPlace, nullptr);
    const auto placesBottom = lastPlace->mapToItem(view.sidebar, QPointF(0, lastPlace->height())).y();
    const auto separatorY = separator->mapToItem(view.sidebar, QPointF()).y();
    EXPECT_TRUE(separator->isVisible());
    EXPECT_GT(separatorY, placesBottom) << width;                                     // REQ-F-031
    EXPECT_LT(separatorY, heading->mapToItem(view.sidebar, QPointF()).y()) << width;  // REQ-F-031
  }
}

TEST(PlacesWindow, EmptyDevicesLeaveNeitherSeparatorNorGap) {
  const SeededUserDirs seeded(2);
  DevicesWindow view;
  ASSERT_TRUE(view.startWith({}, {}));
  auto* separator = view.find("sidebarSectionSeparator");
  auto* devices = view.find("devicesPanel");
  auto* places = view.find("placesPanel");
  ASSERT_TRUE(separator != nullptr && devices != nullptr && places != nullptr);
  EXPECT_FALSE(separator->isVisible());  // REQ-F-032
  EXPECT_FALSE(devices->isVisible());
  EXPECT_NEAR(view.sidebar->property("contentHeight").toReal(), places->height(), 1.0);
}

TEST(PlacesWindow, SidebarSectionsSizeToTheirRows) {
  for (const auto& [places, deviceRows] : {std::pair{1, 1}, std::pair{9, 20}}) {  // 3 and 30 rows in all
    const SeededUserDirs seeded(places);
    DevicesWindow view;
    QList<StorageVolume> volumes;
    for (int row = 0; row < deviceRows; ++row) {
      volumes.append(files_test::storageVolume(QStringLiteral("v%1").arg(row, 2, 10, QLatin1Char('0')), "stick"));
    }
    volumes.first().mountPoints = {"/media/a"};
    ASSERT_TRUE(view.startWith({files_test::storageDrive("stick")}, volumes));
    auto* separator = view.find("sidebarSectionSeparator");
    auto* devices = view.find("devicesPanel");
    auto* placesPanel = view.find("placesPanel");
    ASSERT_TRUE(QTest::qWaitFor(
        [&] { return view.devices_list->property("count").toInt() == deviceRows + (deviceRows > 1 ? 1 : 0); }));
    const auto expected = placesPanel->height() + separator->height() + devices->height();
    EXPECT_NEAR(view.sidebar->property("contentHeight").toReal(), expected, 1.0) << places + 1 + deviceRows;
    EXPECT_NEAR(view.places->height(), view.places->property("contentHeight").toReal(), 1.0);  // REQ-F-033
    EXPECT_NEAR(view.devices_list->height(), view.devices_list->property("contentHeight").toReal(), 1.0);
  }
}

TEST(PlacesWindow, NoSidebarChildSizesAsAProportionOfTheSidebar) {
  const QRegularExpression proportional(R"re(height\s*\*\s*0?\.\d|height\s*/\s*\d)re");
  for (const auto* file :
       {"qml/Main.qml", "qml/places/SidebarPanel.qml", "qml/places/PlacesPanel.qml", "qml/places/DevicesPanel.qml"}) {
    QFile source(QStringLiteral(FILES_SOURCE_DIR "/apps/files/") + QString::fromLatin1(file));
    ASSERT_TRUE(source.open(QIODevice::ReadOnly)) << file;
    const auto text = QString::fromUtf8(source.readAll());
    const auto match = proportional.match(text);
    EXPECT_FALSE(match.hasMatch()) << file << ": " << match.captured().toStdString();
  }
}

TEST(PlacesWindow, CrossingIntoDevicesRevealsTheFocusedRow) {
  const SeededUserDirs seeded(static_cast<int>(SeededUserDirs::kKeys.size()));
  DevicesWindow view;
  ASSERT_TRUE(view.startWith({files_test::storageDrive("stick")}, {files_test::storageVolume("usb", "stick")}));
  view.window->setMinimumHeight(0);
  view.window->resize(800, 260);
  QTest::qWait(30);
  view.sidebar->forceActiveFocus();
  view.controller.sidebarNavigator()->setCursor(SidebarNavigator::Places, view.controller.places()->rowCount() - 1);
  EXPECT_TRUE(view.press(Qt::Key_Down));
  ASSERT_EQ(view.controller.sidebarNavigator()->section(), SidebarNavigator::Devices);
  auto* row = view.deviceRow("usb");
  ASSERT_NE(row, nullptr);
  ASSERT_TRUE(QTest::qWaitFor([&] {
    const auto top = row->mapToItem(view.sidebar, QPointF()).y();
    return top >= -0.5 && top + row->height() <= view.sidebar->height() + 1;  // REQ-F-053
  }));
}

TEST(PlacesWindow, DeviceRowsCentreIconAndRemovalControlAndAbsorbWidth) {
  DevicesWindow view;
  view.probe->set("/media/stick", kTerabyte, kFree);
  ASSERT_TRUE(view.startWith(
      {files_test::storageDrive("stick"), files_test::storageDrive("other")},
      {mountedVolume("measured", "stick", "/media/stick"), files_test::storageVolume("plain", "other")}));
  ASSERT_TRUE(QTest::qWaitFor([&] { return view.part("measured", "capacityBar")->opacity() == 1.0; }));
  EXPECT_EQ(view.part("plain", "capacityBar")->opacity(), 0.0);
  EXPECT_EQ(view.part("plain", "capacityText")->property("rawText").toString(),
            view.controller.devices()->data(
                view.controller.devices()->index(view.controller.devices()->findRow("plain")), DevicesModel::State));
  for (const auto* target : {"measured", "plain"}) {
    auto* body = view.part(target, "deviceRowBody");
    ASSERT_NE(body, nullptr) << target;
    // Spacing alone separates the columns (REQ-F-034).
    for (auto* child : body->findChildren<QQuickItem*>()) {
      EXPECT_FALSE(QString::fromUtf8(child->metaObject()->className()).contains("Separator")) << target;
    }
    EXPECT_NEAR(centreY(view.part(target, "deviceIcon"), body), body->height() / 2, 1.0) << target;  // REQ-F-035
  }
  EXPECT_NEAR(centreY(view.part("measured", "deviceRemoveButton"), view.part("measured", "deviceRowBody")),
              view.part("measured", "deviceRowBody")->height() / 2, 1.0);  // REQ-F-040
  EXPECT_FALSE(view.part("plain", "deviceRemoveButton")->isVisible());     // Not mounted, nothing to remove.
  // Measured or not, mounted or not, every row is equally tall (REQ-F-043).
  EXPECT_NEAR(view.part("plain", "deviceRowBody")->height(), view.part("measured", "deviceRowBody")->height(), 0.5);
  view.setSidebarWidth(220);
  auto* caption = view.part("measured", "capacityText");
  EXPECT_EQ(evaluateIn(caption, "Controls.ToolTip.text"), caption->property("rawText"));
  EXPECT_EQ(evaluateIn(view.part("measured", "deviceRowBody"), "Accessible.description"), caption->property("rawText"));
  const auto iconWidth = view.part("measured", "deviceIcon")->width();
  const auto buttonWidth = view.part("measured", "deviceRemoveButton")->width();
  const auto contentWidth = view.part("measured", "deviceContent")->width();
  view.setSidebarWidth(400);
  EXPECT_EQ(view.part("measured", "deviceIcon")->width(), iconWidth);  // REQ-F-038
  EXPECT_EQ(view.part("measured", "deviceRemoveButton")->width(), buttonWidth);
  EXPECT_NEAR(view.part("measured", "deviceContent")->width() - contentWidth, 180.0, 1.0);
}

TEST(PlacesWindow, ExternalAndOpticalRowsShowOneSharedEjectControl) {
  DevicesWindow view;
  ASSERT_TRUE(
      view.startWith({files_test::storageDrive("stick"), opticalDrive("dvd", true)},
                     {mountedVolume("usb", "stick", "/media/usb"), mountedVolume("disc", "dvd", "/media/disc")}));
  QVariant source;
  for (const auto* target : {"usb", "disc"}) {
    auto* row = view.deviceRow(target);
    ASSERT_NE(row, nullptr) << target;
    int visibleButtons = 0;
    for (auto* child : row->findChildren<QQuickItem*>()) {
      const auto className = QString::fromUtf8(child->metaObject()->className());
      visibleButtons +=
          child->isVisible() && (className.contains("Button") || className.contains("HnIconButton")) ? 1 : 0;
    }
    EXPECT_EQ(visibleButtons, 1) << target;  // REQ-F-010: no separate Unmount while mounted
    const auto icon = evaluateIn(view.part(target, "deviceRemoveButton"), "icon.name || icon.source.toString()");
    if (source.isValid()) {
      EXPECT_EQ(icon, source);  // REQ-F-014
    }
    source = icon;
  }
  EXPECT_TRUE(source.toString().contains("eject"));
  // The shared glyph is disambiguated by its accessible name (REQ-NF-002).
  EXPECT_NE(evaluateIn(view.part("usb", "deviceRemoveButton"), "Accessible.name").toString(),
            evaluateIn(view.part("disc", "deviceRemoveButton"), "Accessible.name").toString());
}

namespace {
void expectAlignedArtwork(QQuickItem* icon, QQuickItem* slot) {
  ASSERT_NE(icon, nullptr);
  ASSERT_NE(slot, nullptr);
  auto* image = icon->findChild<QQuickItem*>();
  ASSERT_NE(image, nullptr);
  ASSERT_TRUE(image->isVisible());
  ASSERT_EQ(image->property("status").toInt(), 1);
  EXPECT_TRUE(image->smooth());
  EXPECT_EQ(image->size(), QSizeF(24, 24));
  EXPECT_EQ(image->size(), slot->size());
  const auto dpr = image->window()->devicePixelRatio();
  const auto position = image->mapToScene({}) * dpr;
  const auto origin = slot->mapToScene({}) * dpr;
  EXPECT_NEAR(position.x(), std::round(origin.x()), 1e-6);
  EXPECT_NEAR(position.y(), std::round(origin.y()), 1e-6);
}
}  // namespace

TEST(PlacesWindow, DeviceArtworkTracksSidebarAndDriveMovement) {
  const SeededUserDirs seeded(6);
  QTemporaryDir root;
  ASSERT_TRUE(files_test::writeTinyTheme(root));
  const auto restore = files_test::scopedIconTheme({root.path()}, "tiny-test-theme");
  DevicesWindow view;
  ASSERT_TRUE(view.startWith({files_test::storageDrive("disk"), files_test::storageDrive("stick")},
                             {mountedVolume("a", "disk", "/media/a"), files_test::storageVolume("b", "disk"),
                              files_test::storageVolume("usb", "stick")}));
  view.window->setMinimumHeight(0);
  view.window->resize(800, 280);
  view.setSidebarWidth(220);
  const auto check = [&](const QString& target) {
    SCOPED_TRACE(target.toStdString());
    expectAlignedArtwork(view.part(target, "deviceFallbackIcon"), view.part(target, "deviceIcon"));
  };
  check("a");
  check("b");
  check("usb");
  ASSERT_TRUE(view.sidebar->property("contentHeight").toReal() > view.sidebar->height());
  view.sidebar->setProperty("contentY", 13.25);
  check("b");
  view.sidebar->setX(view.sidebar->x() + 0.375);
  check("a");
  check("usb");
  view.setSidebarWidth(400);
  check("b");
  check("usb");
  for (const int count : {2, 4}) {
    view.controller.sidebarDevices()->activate("disk");
    ASSERT_TRUE(QTest::qWaitFor([&] {
      return view.devices_list->property("count").toInt() == count && view.part("usb", "deviceIcon") != nullptr;
    }));
    check("usb");
  }
  check("a");
  check("b");
}

TEST(PlacesWindow, DeviceIconsTrackMetadataAndTheme) {
  QTemporaryDir root;
  ASSERT_TRUE(files_test::writeIconTheme(root, "devices",
                                         {"drive-ssd-symbolic", "drive-ssd", "drive-harddisk", "drive-optical"}));
  ASSERT_TRUE(files_test::writeIconTheme(root, "alternate", {"media-optical-symbolic"}));
  ASSERT_TRUE(files_test::writeIconTheme(root, "minimal", {"drive-removable-media"}));
  const auto restore = files_test::scopedIconTheme({root.path()}, "devices");
  DevicesWindow view;
  auto disk = files_test::storageDrive("disk");
  disk.rotationRate = 0;
  ASSERT_TRUE(view.startWith({disk, opticalDrive("dvd", true)},
                             {files_test::storageVolume("usb", "disk"), files_test::storageVolume("disc", "dvd")}));
  const auto renders = [&](const QString& target, const QString& name) {
    const bool ready = QTest::qWaitFor([&] {
      auto* icon = view.part(target, "deviceThemeIcon");
      if (icon == nullptr || !icon->isVisible() || icon->property("name").toString() != name) {
        return false;
      }
      const auto images = icon->findChildren<QQuickItem*>();
      return !images.isEmpty() && images.first()->property("status").toInt() == 1 &&
             images.first()->property("source").toUrl().path() == "/" + name;
    });
    if (ready) {
      auto* icon = view.part(target, "deviceThemeIcon");
      const bool symbolic = name.endsWith("-symbolic");
      EXPECT_EQ(icon->property("rendering").toInt(),
                evaluateIn(icon, symbolic ? "HnIcon.Semantic" : "HnIcon.Original").toInt());
      if (symbolic) {
        EXPECT_EQ(icon->property("normalColor"), evaluateIn(icon, "HoloniightPalette.textPrimary"));
      }
      expectAlignedArtwork(icon, view.part(target, "deviceIcon"));
    }
    return ready;
  };
  ASSERT_TRUE(renders("usb", "drive-ssd-symbolic"));
  auto* deviceIcon = view.part("usb", "deviceThemeIcon");
  EXPECT_EQ(deviceIcon->width(), evaluateIn(deviceIcon, "HnMetrics.iconSize(HnControlSize.Hero)").toReal());
  EXPECT_EQ(deviceIcon->width(), deviceIcon->property("size").toInt());
  ASSERT_TRUE(renders("disc", "drive-optical"));
  const auto revision = view.controller.driveIconRevision();
  view.storage_backend.drives.first().rotationRate = 5400;
  view.storage_backend.publish();
  ASSERT_NE(view.controller.driveIconRevision(), revision);
  ASSERT_EQ(view.controller.driveIconName("disk"), "drive-harddisk");
  ASSERT_TRUE(renders("usb", "drive-harddisk"));

  auto* theme = view.engine.singletonInstance<QObject*>("Holonight.Core", "HolonightTheme");
  ASSERT_NE(theme, nullptr);
  QIcon::setFallbackThemeName("alternate");
  QIcon::setThemeName("minimal");
  ASSERT_TRUE(QMetaObject::invokeMethod(theme, "themeChanged"));
  ASSERT_TRUE(renders("disc", "media-optical-symbolic"));
  QIcon::setFallbackThemeName("minimal");
  ASSERT_TRUE(QMetaObject::invokeMethod(theme, "themeChanged"));
  ASSERT_TRUE(renders("disc", "drive-removable-media"));

  // Force HnIcon to reject a non-empty request after a successful lookup.
  auto* themed = view.part("disc", "deviceThemeIcon");
  ASSERT_TRUE(themed->setProperty("name", "invalid/name"));
  ASSERT_TRUE(themed->property("hasError").toBool());
  EXPECT_FALSE(themed->isVisible());
  auto* fallback = view.part("disc", "deviceFallbackIcon");
  ASSERT_NE(fallback, nullptr);
  EXPECT_EQ(fallback->property("normalColor"), evaluateIn(fallback, "HoloniightPalette.textPrimary"));
  expectAlignedArtwork(fallback, view.part("disc", "deviceIcon"));
}

TEST(PlacesWindow, DeviceRowsFallBackToABundledIcon) {
  QTemporaryDir root;
  ASSERT_TRUE(files_test::writeTinyTheme(root));
  const auto restore = files_test::scopedIconTheme({root.path()}, "tiny-test-theme");
  DevicesWindow view;
  ASSERT_TRUE(view.startWith({files_test::storageDrive("stick")}, {files_test::storageVolume("usb", "stick")}));
  ASSERT_TRUE(view.controller.driveIconName("stick").isEmpty());
  auto* fallback = view.part("usb", "deviceFallbackIcon");
  ASSERT_NE(fallback, nullptr);
  ASSERT_TRUE(QTest::qWaitFor([&] {
    const auto images = fallback->findChildren<QQuickItem*>();
    return fallback->isVisible() && !images.isEmpty() && images.first()->property("status").toInt() == 1;
  }));  // REQ-F-037
  EXPECT_EQ(fallback->property("normalColor"), evaluateIn(fallback, "HoloniightPalette.textPrimary"));
  expectAlignedArtwork(fallback, view.part("usb", "deviceIcon"));
}

TEST(PlacesWindow, CapacityBarFillsUsedSpaceInThresholdColours) {
  DevicesWindow view;
  view.probe->set("/media/usb", kTerabyte, kFree);
  ASSERT_TRUE(view.startWith({files_test::storageDrive("stick")}, {mountedVolume("usb", "stick", "/media/usb")}));
  ASSERT_TRUE(QTest::qWaitFor([&] { return view.part("usb", "capacityBar")->opacity() == 1.0; }));
  auto* bar = view.part("usb", "capacityBar");
  auto* fill = bar->findChild<QQuickItem*>("capacityFill");
  ASSERT_NE(fill, nullptr);
  EXPECT_NEAR(fill->width(), bar->width() * (1.0 - (345.0 / 1000.0)), 1.0);  // REQ-F-046
  EXPECT_EQ(view.part("usb", "capacityText")->property("rawText").toString(),
            QLocale().formattedDataSize(static_cast<qint64>(kFree), 0, QLocale::DataSizeSIFormat) + " free of " +
                QLocale().formattedDataSize(static_cast<qint64>(kTerabyte), 0, QLocale::DataSizeSIFormat));
  const QList<std::pair<double, const char*>> thresholds{
      {0.899, "primary"}, {0.90, "accentViolet"}, {0.949, "accentViolet"}, {0.95, "warning"}, {0.999, "warning"},
  };
  for (const auto& [fraction, role] : thresholds) {
    bar->setProperty("fraction", fraction);
    const auto expected = evaluateIn(bar, QStringLiteral("HoloniightPalette.") + role).value<QColor>();
    EXPECT_EQ(fill->property("color").value<QColor>(), expected) << fraction;  // REQ-F-047, REQ-F-048
  }
}

TEST(PlacesWindow, PlacesQmlComposesNoStockProgressBar) {
  QDirIterator files(QStringLiteral(FILES_SOURCE_DIR "/apps/files/qml/places"), {"*.qml"}, QDir::Files);
  const QRegularExpression instantiation(R"re(\bProgressBar\s*\{)re");
  while (files.hasNext()) {
    QFile file(files.next());
    ASSERT_TRUE(file.open(QIODevice::ReadOnly));
    EXPECT_FALSE(instantiation.match(QString::fromUtf8(file.readAll())).hasMatch())
        << file.fileName().toStdString();  // REQ-C-005
  }
}

TEST(PlacesWindow, SidebarKeysCrossActivateAndRemove) {
  const SeededUserDirs seeded(1);
  DevicesWindow view;
  auto dock = files_test::storageDrive("dock", false);
  dock.canPowerOff = false;
  auto stuck = mountedVolume("stuck", "dock", "/media/stuck");
  stuck.canUnmount = false;  // No verb at all (REQ-F-022).
  ASSERT_TRUE(view.startWith(
      {files_test::storageDrive("stick"), files_test::storageDrive("stick2"), internalDrive("disk"),
       opticalDrive("dvd", true), dock},
      {files_test::storageVolume("usb", "stick"), mountedVolume("usb2", "stick2", "/media/usb2"),
       mountedVolume("internal", "disk", "/mnt/data"), mountedVolume("disc", "dvd", "/media/disc"), stuck}));
  ASSERT_EQ(view.controller.devices()->rowCount(), 5);
  auto* navigator = view.controller.sidebarNavigator();
  const auto lastPlace = view.controller.places()->rowCount() - 1;
  const auto lastDevice = view.controller.devices()->rowCount() - 1;

  // Crossing both ways, with Down/j and Up/k, and refusal at both ends (REQ-F-050..052, REQ-F-054).
  view.sidebar->forceActiveFocus();
  navigator->setCursor(SidebarNavigator::Places, lastPlace);
  EXPECT_TRUE(view.press(Qt::Key_J, "j"));
  EXPECT_EQ(navigator->section(), SidebarNavigator::Devices);
  EXPECT_TRUE(view.press(Qt::Key_K, "k"));
  EXPECT_EQ(navigator->section(), SidebarNavigator::Places);
  EXPECT_TRUE(view.press(Qt::Key_Down));
  EXPECT_TRUE(view.press(Qt::Key_Up));
  EXPECT_EQ(navigator->index(), lastPlace);
  navigator->setCursor(SidebarNavigator::Places, 0);
  EXPECT_TRUE(view.press(Qt::Key_Up));
  EXPECT_TRUE(view.press(Qt::Key_K, "k"));
  navigator->setCursor(SidebarNavigator::Devices, lastDevice);
  EXPECT_TRUE(view.press(Qt::Key_Down));
  EXPECT_TRUE(view.press(Qt::Key_J, "j"));
  EXPECT_EQ(navigator->index(), lastDevice);

  // Activation keys follow the cursor: a place navigates, a device mounts (REQ-F-054).
  itemAtIndex(view.places, lastPlace)->setProperty("path", view.dir.filePath("target"));
  for (const auto key : {Qt::Key_Return, Qt::Key_Enter, Qt::Key_Space, Qt::Key_L}) {
    view.controller.open(view.dir.path());
    ASSERT_TRUE(QTest::qWaitFor([&] { return !view.controller.scanning(); }));
    view.sidebar->forceActiveFocus();
    navigator->setCursor(SidebarNavigator::Places, lastPlace);
    EXPECT_TRUE(view.press(key, key == Qt::Key_L       ? QStringLiteral("l")
                                : key == Qt::Key_Space ? QStringLiteral(" ")
                                                       : QStringLiteral("\r")));
    ASSERT_TRUE(QTest::qWaitFor([&] { return !view.controller.scanning(); }));
    EXPECT_EQ(view.controller.currentPath(), view.dir.filePath("target")) << key;

    view.storage_backend.calls.clear();
    view.focusDevice("usb");
    EXPECT_TRUE(view.press(key, key == Qt::Key_L       ? QStringLiteral("l")
                                : key == Qt::Key_Space ? QStringLiteral(" ")
                                                       : QStringLiteral("\r")));
    ASSERT_TRUE(QTest::qWaitFor([&] { return !view.storage_backend.calls.isEmpty(); })) << key;
    EXPECT_EQ(view.storage_backend.calls.last().operation, StorageOperation::Mount);
    view.finishLastCall("org.freedesktop.UDisks2.Error.Failed");
  }

  // X runs the focused row's one verb (REQ-F-021).
  const QList<std::tuple<const char*, StorageOperation, const char*>> removals{
      {"usb2", StorageOperation::PowerOff, "stick2"},
      {"internal", StorageOperation::Unmount, "internal"},
      {"disc", StorageOperation::Eject, "dvd"},
  };
  for (const auto& [row, operation, target] : removals) {
    view.storage_backend.calls.clear();
    view.focusDevice(row);
    EXPECT_TRUE(view.press(Qt::Key_X, "x"));
    const auto reached = files_test::removalCall(view.storage_backend);
    EXPECT_EQ(reached.operation, operation) << row;
    EXPECT_EQ(reached.targetId, target) << row;
    if (reached.operation != StorageOperation::Unmount) {
      view.finishLastCall();
    }
    ASSERT_TRUE(QTest::qWaitFor([&] { return !view.storage.busy(target); })) << row;
  }

  // No control, no operation, no error (REQ-F-022); Shift+X stays unhandled (REQ-F-024).
  view.storage_backend.calls.clear();
  view.storage_backend.publish();
  ASSERT_TRUE(QTest::qWaitFor([&] { return view.controller.devices()->findRow("stuck") >= 0; }));
  view.focusDevice("stuck");
  EXPECT_FALSE(view.part("stuck", "deviceRemoveButton")->isVisible());
  EXPECT_TRUE(view.press(Qt::Key_X, "x"));
  EXPECT_FALSE(view.press(Qt::Key_X, "X", Qt::ShiftModifier));
  QTest::qWait(20);
  EXPECT_TRUE(view.storage_backend.calls.isEmpty());
  EXPECT_TRUE(view.controller.devices()->errorMessage().isEmpty());
}

TEST(PlacesWindow, RemovalKeyIsSuppressedWhileAModeOrPromptOrQuickLookHoldsTheWindow) {
  DevicesWindow view;
  ASSERT_TRUE(view.startWith({files_test::storageDrive("stick")}, {mountedVolume("usb", "stick", "/media/usb")}));
  const auto tryRemove = [&] {
    view.focusDevice("usb");
    // Acceptance varies (a prompt's window filter swallows the key); no storage call is the contract.
    std::ignore = view.press(Qt::Key_X, "x");
    QTest::qWait(20);
    return view.storage_backend.calls.size();
  };
  view.controller.handleKey("j");  // Onto "target/", a real entry for VISUAL and the trash prompt.
  view.controller.handleKey("v");
  EXPECT_EQ(tryRemove(), 0);  // VISUAL (REQ-F-023)
  QTest::keyClick(view.window, Qt::Key_Escape);
  view.controller.handleKey("D");
  ASSERT_TRUE(view.controller.tasks()->hasPrompt());
  EXPECT_EQ(tryRemove(), 0);  // Task prompt
  view.controller.handleKey("n");
  ASSERT_FALSE(view.controller.tasks()->hasPrompt());
  view.controller.handleKey("j");  // file.txt, previewable
  ASSERT_TRUE(QTest::qWaitFor([&] { return view.controller.preview()->quickLookEligible(); }, 5000));
  view.controller.handleKey(" ");
  ASSERT_TRUE(view.controller.quickLookOpen());
  EXPECT_EQ(tryRemove(), 0);  // Quick Look
  view.controller.handleKey("Escape");
  ASSERT_FALSE(view.controller.quickLookOpen());
  EXPECT_EQ(tryRemove(), 1);  // And unsuppressed once all three have cleared.
}

TEST(PlacesWindow, ClickingTheRemovalControlDoesNotAlsoActivateTheRow) {
  DevicesWindow view;
  ASSERT_TRUE(view.startWith({files_test::storageDrive("stick")}, {mountedVolume("usb", "stick", "/media/usb")}));
  ASSERT_TRUE(view.controller.devices()->data(view.controller.devices()->index(0), DevicesModel::CanActivate).toBool());
  const auto location = view.controller.currentPath();
  auto* button = view.part("usb", "deviceRemoveButton");
  ASSERT_NE(button, nullptr);
  const auto point = button->mapToScene(QPointF(button->width() / 2, button->height() / 2)).toPoint();
  QTest::mouseClick(view.window, Qt::LeftButton, Qt::NoModifier, point);
  ASSERT_TRUE(QTest::qWaitFor([&] { return !view.storage_backend.calls.isEmpty(); }));
  QTest::qWait(20);
  ASSERT_EQ(view.storage_backend.calls.size(), 1);  // The power-off's first step: unmounting the volume.
  EXPECT_EQ(view.storage_backend.calls.first().operation, StorageOperation::Unmount);
  EXPECT_EQ(view.controller.currentPath(), location);  // Not opened as well.
  // The row body itself still activates, which opens the mount.
  view.finishLastCall("org.freedesktop.UDisks2.Error.Failed");
  auto* body = view.part("usb", "deviceRowBody");
  QTest::mouseClick(view.window, Qt::LeftButton, Qt::NoModifier,
                    body->mapToScene(QPointF(20, body->height() / 2)).toPoint());
  ASSERT_TRUE(QTest::qWaitFor([&] { return view.controller.currentPath() == "/media/usb"; }));
}

TEST(PlacesWindow, DeviceErrorsReachTheStatusBarNotTheSidebar) {
  DevicesWindow view;
  ASSERT_TRUE(view.startWith({files_test::storageDrive("stick")}, {mountedVolume("usb", "stick", "/media/usb")}));
  EXPECT_EQ(view.find("devicesError"), nullptr);
  view.focusDevice("usb");
  EXPECT_TRUE(view.press(Qt::Key_X, "x"));
  ASSERT_TRUE(QTest::qWaitFor([&] { return !view.storage_backend.calls.isEmpty(); }));
  view.finishLastCall("org.freedesktop.UDisks2.Error.NotAuthorizedDismissed");
  EXPECT_EQ(view.controller.statusMessage(), DevicesModel::tr("Authorization was canceled."));
  for (auto* child : view.sidebar->findChildren<QQuickItem*>()) {
    const auto rawText = child->property("rawText");
    if (rawText.isValid() && child->isVisible()) {
      EXPECT_NE(rawText.toString(), view.controller.statusMessage());
    }
  }
}

TEST(PlacesWindow, SharedNavigationProfilesAndSectionPaging) {
  for (const bool vim : {false, true}) {
    SCOPED_TRACE(vim);
    const SeededUserDirs seeded(9);
    files_test::writeFile(seeded.config_home, "holonight/config.toml",
                          vim ? "[input]\nnavigation = 'vim-navigation'\n" : "[input]\nnavigation = 'standard'\n");
    DevicesWindow view;
    ASSERT_TRUE(view.startWith({files_test::storageDrive("stick")}, {files_test::storageVolume("usb", "stick")}));
    auto* navigator = view.controller.sidebarNavigator();
    view.sidebar->forceActiveFocus();
    navigator->setCursor(SidebarNavigator::Places, 0);
    EXPECT_FALSE(view.press(Qt::Key_J, "j", Qt::AltModifier));
    EXPECT_EQ(navigator->index(), 0);
    EXPECT_EQ(view.press(Qt::Key_J, "j"), vim);
    EXPECT_EQ(navigator->index(), vim ? 1 : 0);
    EXPECT_TRUE(view.press(Qt::Key_End));
    EXPECT_EQ(navigator->section(), SidebarNavigator::Devices);
    EXPECT_TRUE(view.press(Qt::Key_Home));
    EXPECT_EQ(navigator->section(), SidebarNavigator::Places);
    EXPECT_EQ(navigator->index(), 0);
    if (vim) {
      EXPECT_TRUE(view.press(Qt::Key_2, "2"));
      EXPECT_TRUE(view.press(Qt::Key_J, "j"));
      EXPECT_EQ(navigator->index(), 2);
      EXPECT_TRUE(view.press(Qt::Key_G, "g"));
      EXPECT_TRUE(view.press(Qt::Key_G, "g"));
      EXPECT_EQ(navigator->index(), 0);
      EXPECT_TRUE(view.press(Qt::Key_D, "d", Qt::ControlModifier));
      EXPECT_TRUE(navigator->section() == SidebarNavigator::Devices || navigator->index() > 0);
    }
    EXPECT_TRUE(view.storage_backend.calls.isEmpty());
  }
}

TEST(PlacesWindow, NativeRestoreDestination) {
  const SeededUserDirs seeded(0);
  PlacesWindow view;
  ASSERT_TRUE(view.start());
  const auto rawFolder = QFile::encodeName(view.dir.filePath("folder")) + '\xff';
  const auto alias = QFile::encodeName(QFile::decodeName(rawFolder));
  const auto rawName = QByteArray("payload\xff");
  const auto source = QFile::encodeName(view.dir.path()) + '/' + rawName;
  const auto cleanup = qScopeGuard([&] {
    std::filesystem::remove_all(rawFolder.constData());
    std::filesystem::remove_all(alias.constData());
    std::filesystem::remove(source.constData());
  });
  ASSERT_TRUE(std::filesystem::create_directory(rawFolder.constData()));
  ASSERT_TRUE(std::filesystem::create_directory(alias.constData()));
  auto* tasks = view.controller.tasks();
  const auto idle = [&] { return !tasks->busy() && !tasks->trashScanning(); };
  auto cancel = std::make_shared<std::atomic_bool>(false);
  for (const auto& folder : {rawFolder, alias}) {
    ASSERT_TRUE(std::ofstream(source.constData()) << "payload");
    ASSERT_TRUE(TrashService::trashEntry(operationPath(source), cancel).complete());
    view.controller.open("trash:/");
    ASSERT_TRUE(QTest::qWaitFor(idle));
    const auto entries = tasks->trashEntries();
    const auto found = std::ranges::find_if(
        entries, [&](const QVariant& entry) { return entry.toMap().value("location").toString() == view.dir.path(); });
    ASSERT_NE(found, entries.end());
    const int index = static_cast<int>(found - entries.begin());
    const auto name = QFile::decodeName(rawName);
    const auto url = HolonightFileBrowser::localUrl(folder);
    for (const auto& invalid : {
             QUrl("file://host/tmp"),
             QUrl("file:relative"),
             QUrl("file:///tmp?x"),
             QUrl("file:///tmp#x"),
             QUrl("file:///tmp%00"),
             QUrl("file:///bad%", QUrl::StrictMode),
         }) {
      EXPECT_FALSE(tasks->restoreTrash(index, invalid, name));
      ASSERT_FALSE(tasks->busy());
    }
    for (const auto& invalid : QStringList{"", ".", "..", "a/b", QString(QChar::Null), QString(QChar(0xdcff))}) {
      EXPECT_FALSE(tasks->restoreTrash(index, url, invalid));
      ASSERT_FALSE(tasks->busy());
    }
    ASSERT_TRUE(tasks->restoreTrash(index, url, name));
    ASSERT_TRUE(QTest::qWaitFor(idle));
    ASSERT_EQ(tasks->lastSummary().succeeded, 1);
    ASSERT_TRUE(std::filesystem::exists((folder + '/' + rawName).constData()));
    EXPECT_FALSE(QFile::exists(QFile::decodeName(folder + '/' + rawName)));
  }

  const auto original = view.dir.filePath("file.txt");
  ASSERT_TRUE(TrashService::trashEntry(original, cancel).complete());
  ASSERT_FALSE(files_test::writeFile(view.dir, "file.txt", "keep").isEmpty());
  tasks->scanTrash();
  ASSERT_TRUE(QTest::qWaitFor(idle));
  const auto entries = tasks->trashEntries();
  const auto found = std::ranges::find_if(
      entries, [&](const QVariant& entry) { return entry.toMap().value("location").toString() == view.dir.path(); });
  ASSERT_NE(found, entries.end());
  ASSERT_TRUE(tasks->restoreTrash(static_cast<int>(found - entries.begin())));
  ASSERT_TRUE(QTest::qWaitFor(idle));
  ASSERT_EQ(tasks->lastSummary().failed, 1);
  EXPECT_TRUE(QFile::exists(seeded.data_home.filePath("Trash/files/file.txt")));
  auto* panel = view.window->findChild<QQuickItem*>("trashView");
  ASSERT_NE(panel, nullptr);
  auto* dialog = panel->findChild<QObject*>("trashRestoreDestination");
  auto* submit = panel->findChild<QObject*>("submitRestoreDestination");
  auto* field = panel->findChild<QObject*>("restoreDestinationName");
  ASSERT_TRUE(dialog && submit && field);
  panel->setProperty("chosenFolder", QUrl("file://remote/tmp"));
  ASSERT_TRUE(QMetaObject::invokeMethod(submit, "clicked"));
  EXPECT_TRUE(dialog->property("visible").toBool());
  EXPECT_TRUE(dialog->property("invalid").toBool());
  EXPECT_FALSE(tasks->busy());
  const auto renamed = QStringLiteral("résumé.txt");
  field->setProperty("text", renamed);
  panel->setProperty("chosenFolder", HolonightFileBrowser::localUrl(rawFolder));
  ASSERT_TRUE(QMetaObject::invokeMethod(submit, "clicked"));
  EXPECT_FALSE(dialog->property("visible").toBool());
  ASSERT_TRUE(QTest::qWaitFor(idle));
  EXPECT_TRUE(std::filesystem::exists((rawFolder + '/' + renamed.toUtf8()).constData()));
  EXPECT_FALSE(std::filesystem::exists((alias + '/' + renamed.toUtf8()).constData()));
  QFile live(original);
  ASSERT_TRUE(live.open(QIODevice::ReadOnly));
  EXPECT_EQ(live.readAll(), "keep");
}

TEST(PlacesWindow, TrashNavigationRestoreConflictAndPermanentConfirmation) {
  const SeededUserDirs seeded(0);
  PlacesWindow view;
  ASSERT_TRUE(view.start());
  auto cancel = std::make_shared<std::atomic_bool>(false);
  const auto original = view.dir.filePath("file.txt");
  ASSERT_TRUE(TrashService::trashEntry(original, cancel).complete());
  ASSERT_FALSE(files_test::writeFile(view.dir, "file.txt", "keep").isEmpty());
  auto* tasks = view.controller.tasks();
  const auto trashRow = findPlaceRow(*view.controller.places(), QStringLiteral("trash:/"));
  ASSERT_GE(trashRow, 0);
  view.sidebar->forceActiveFocus();
  view.controller.sidebarNavigator()->setCursor(SidebarNavigator::Places, trashRow);
  sendKey(view.sidebar, Qt::Key_Return, QStringLiteral("\r"));
  ASSERT_TRUE(view.controller.trashView());
  ASSERT_TRUE(QTest::qWaitFor([&] { return !tasks->trashScanning(); }));
  auto* panel = view.window->findChild<QQuickItem*>("trashView");
  ASSERT_NE(panel, nullptr);
  EXPECT_TRUE(panel->isVisible());
  int index = -1;
  const auto entries = tasks->trashEntries();
  for (qsizetype row = 0; row < entries.size(); ++row) {
    const auto item = entries.at(row).toMap();
    if (item.value("name").toString() == "file.txt" && item.value("location").toString() == view.dir.path()) {
      index = static_cast<int>(row);
      break;
    }
  }
  ASSERT_GE(index, 0);
  tasks->restoreTrash(index);
  ASSERT_TRUE(QTest::qWaitFor([&] { return !tasks->busy() && !tasks->trashScanning(); }));
  EXPECT_EQ(tasks->lastSummary().failed, 1);
  auto* destination = panel->findChild<QObject*>("trashRestoreDestination");
  ASSERT_NE(destination, nullptr);
  EXPECT_TRUE(destination->property("visible").toBool());
  ASSERT_TRUE(QMetaObject::invokeMethod(destination, "reject"));

  tasks->deleteTrash(index);
  ASSERT_EQ(tasks->promptKind(), TaskManager::PromptKind::PermanentDeleteConfirm);
  auto* confirmation = panel->findChild<QObject*>("trashDeleteConfirmation");
  ASSERT_NE(confirmation, nullptr);
  EXPECT_TRUE(confirmation->property("visible").toBool());
  ASSERT_TRUE(QMetaObject::invokeMethod(confirmation, "reject"));
  EXPECT_FALSE(tasks->hasPrompt());
  EXPECT_TRUE(QFile::exists(seeded.data_home.filePath("Trash/files/file.txt")));

  tasks->deleteTrash(index);
  ASSERT_TRUE(QMetaObject::invokeMethod(confirmation, "accept"));
  ASSERT_TRUE(QTest::qWaitFor([&] { return !tasks->busy() && !tasks->trashScanning(); }));
  EXPECT_FALSE(QFile::exists(seeded.data_home.filePath("Trash/files/file.txt")));
  QFile live(original);
  ASSERT_TRUE(live.open(QIODevice::ReadOnly));
  EXPECT_EQ(live.readAll(), "keep");
  for (const auto& name : {"first", "second"}) {
    ASSERT_TRUE(TrashService::trashEntry(files_test::writeFile(view.dir, name), cancel).complete());
  }
  tasks->scanTrash();
  ASSERT_TRUE(QTest::qWaitFor([&] { return !tasks->trashScanning(); }));
  const auto beforeEmpty = tasks->trashEntries();
  tasks->emptyTrash();
  ASSERT_EQ(tasks->promptKind(), TaskManager::PromptKind::PermanentDeleteConfirm);
  EXPECT_EQ(tasks->trashConfirmCount(), beforeEmpty.size());
  ASSERT_TRUE(QMetaObject::invokeMethod(confirmation, "reject"));
  EXPECT_TRUE(QFile::exists(seeded.data_home.filePath("Trash/files/first")));

  // Only accept Empty Trash when the snapshot contains exclusively this test's fixtures.
  if (beforeEmpty.size() == 2 && std::ranges::all_of(beforeEmpty, [&view](const auto& item) {
        return item.toMap().value("location").toString() == view.dir.path();
      })) {
    tasks->emptyTrash();
    ASSERT_TRUE(TrashService::trashEntry(files_test::writeFile(view.dir, "after-prompt"), cancel).complete());
    ASSERT_TRUE(QFile::remove(seeded.data_home.filePath("Trash/files/second")));
    ASSERT_TRUE(QMetaObject::invokeMethod(confirmation, "accept"));
    ASSERT_TRUE(QTest::qWaitFor([&] { return !tasks->busy() && !tasks->trashScanning(); }));
    EXPECT_EQ(tasks->lastSummary().succeeded, 1);
    EXPECT_EQ(tasks->lastSummary().failed, 1);
    EXPECT_TRUE(QFile::exists(seeded.data_home.filePath("Trash/files/after-prompt")));
  }

  view.controller.goBack();
  EXPECT_FALSE(view.controller.trashView());
  EXPECT_EQ(view.controller.currentPath(), view.dir.path());
}

TEST(PlacesWindow, DriveKeyboardCursorRecoversWithoutRepeatingRemoval) {
  DevicesWindow view;
  ASSERT_TRUE(
      view.startWith({files_test::storageDrive()}, {files_test::storageVolume("a"), files_test::storageVolume("b")}));
  auto* navigator = view.controller.sidebarNavigator();
  view.focusDevice("drive");
  EXPECT_FALSE(navigator->moveDown());
  ASSERT_TRUE(view.press(Qt::Key_Return));
  ASSERT_TRUE(QTest::qWaitFor([&] { return view.deviceRow("b") != nullptr; }));
  EXPECT_FALSE(view.part("a", "deviceRemoveButton")->isVisible());
  ASSERT_TRUE(view.press(Qt::Key_Space, " "));
  ASSERT_TRUE(QTest::qWaitFor([&] { return view.devices_list->property("count").toInt() == 1; }));
  view.storage_backend.volumes.last().mountPoints = {"/media/b"};
  view.storage_backend.publish();
  ASSERT_TRUE(QTest::qWaitFor([&] { return view.deviceRow("b") != nullptr; }));
  auto* columns = view.part("b", "deviceColumns");
  EXPECT_EQ(columns->x() - view.part("drive", "deviceColumns")->x(),
            evaluateIn(columns, "HnMetrics.internalSpacing(HnControlSize.Normal)").toReal());
  auto* partitionButton = view.part("b", "deviceRemoveButton");
  auto* driveButton = view.part("drive", "deviceRemoveButton");
  const auto* const artwork = "icon.name || icon.source.toString()";
  EXPECT_TRUE(evaluateIn(driveButton, artwork).toString().contains("eject"));
  EXPECT_EQ(evaluateIn(partitionButton, artwork), evaluateIn(driveButton, artwork));
  for (const auto* label : {"Accessible.name", "Controls.ToolTip.text"}) {
    EXPECT_EQ(evaluateIn(partitionButton, label), SidebarDevicesModel::tr("Unmount partition"));
    EXPECT_EQ(evaluateIn(driveButton, label), SidebarDevicesModel::tr("Safely remove drive"));
  }
  EXPECT_TRUE(navigator->moveDown());
  EXPECT_TRUE(navigator->moveDown());
  ASSERT_TRUE(view.press(Qt::Key_X, "x"));
  EXPECT_EQ(files_test::removalCall(view.storage_backend).operation, StorageOperation::Unmount);
  ASSERT_EQ(navigator->index(), 0);
  ASSERT_EQ(navigator->section(), SidebarNavigator::Devices);
  QKeyEvent repeat(QEvent::KeyPress, Qt::Key_X, Qt::NoModifier, "x", true);
  QCoreApplication::sendEvent(view.sidebar, &repeat);
  QCoreApplication::processEvents();
  EXPECT_EQ(view.storage_backend.calls.size(), 1);
  ASSERT_TRUE(view.press(Qt::Key_X, "x"));
  ASSERT_TRUE(QTest::qWaitFor([&] { return view.storage_backend.calls.size() == 2; }));
  EXPECT_EQ(view.storage_backend.calls.last().operation, StorageOperation::PowerOff);
}

TEST(PlacesWindow, DriveEjectClickIsIndependentOfExpansion) {
  DevicesWindow view;
  ASSERT_TRUE(
      view.startWith({files_test::storageDrive()}, {files_test::storageVolume("a"), files_test::storageVolume("b")}));
  const auto click = [&](QQuickItem* item) {
    const auto point = item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint();
    QTest::mouseClick(view.window, Qt::LeftButton, Qt::NoModifier, point);
  };
  auto* forward = view.find("historyForwardButton")->findChild<QQuickItem*>("hnIconButtonIcon");
  ASSERT_NE(forward, nullptr);
  auto* chevron = view.part("drive", "driveChevron");
  ASSERT_NE(chevron, nullptr);
  EXPECT_EQ(chevron->property("name"), forward->property("name"));
  EXPECT_EQ(chevron->property("size"), forward->property("size"));
  EXPECT_EQ(chevron->rotation(), 0);
  auto* body = view.part("drive", "deviceRowBody");
  ASSERT_NE(body, nullptr);
  click(body);
  ASSERT_TRUE(QTest::qWaitFor([&] { return view.deviceRow("b") != nullptr; }));
  EXPECT_EQ(view.part("drive", "driveChevron")->rotation(), 90);
  auto* button = view.part("drive", "deviceRemoveButton");
  ASSERT_NE(button, nullptr);
  EXPECT_EQ(evaluateIn(button, "Accessible.name"), SidebarDevicesModel::tr("Safely remove drive"));
  click(button);
  ASSERT_TRUE(QTest::qWaitFor([&] { return !view.storage_backend.calls.isEmpty(); }));
  EXPECT_EQ(view.storage_backend.calls.first().operation, StorageOperation::PowerOff);
  EXPECT_EQ(view.controller.sidebarDevices()->rowCount(), 3);
}

TEST(ContextMenu, TrashRefreshAndRestore) {
  const SeededUserDirs seeded(0);
  PlacesWindow view;
  ASSERT_TRUE(view.start());
  const auto source = view.dir.filePath("file.txt");
  ASSERT_TRUE(TrashService::trashEntry(source, std::make_shared<std::atomic_bool>(false)).complete());
  view.controller.open("trash:/");
  auto* tasks = view.controller.tasks();
  auto* list = view.window->findChild<QQuickItem*>("trashEntries");
  ASSERT_NE(list, nullptr);
  const auto active = [&] { return view.window->property("contextMenuVisible").toBool(); };
  const auto selectFixture = [&] {
    if (!QTest::qWaitFor([&] { return !tasks->trashScanning() && !tasks->busy(); })) {
      return false;
    }
    const auto entries = tasks->trashEntries();
    for (qsizetype row = 0; row < entries.size(); ++row) {
      if (entries.at(row).toMap().value("location").toString() == view.dir.path()) {
        list->setProperty("currentIndex", static_cast<int>(row));
        list->forceActiveFocus();
        return true;
      }
    }
    return false;
  };
  ASSERT_TRUE(selectFixture());
  QTest::keyClick(view.window, Qt::Key_Menu);
  ASSERT_TRUE(QTest::qWaitFor(active));
  tasks->scanTrash();
  ASSERT_TRUE(QTest::qWaitFor([&] { return !active(); }));
  ASSERT_TRUE(selectFixture());
  QTest::keyClick(view.window, Qt::Key_F10, Qt::ShiftModifier);
  ASSERT_TRUE(QTest::qWaitFor(active));
  for (int step = 0; step < 3; ++step) {
    QTest::keyClick(view.window, Qt::Key_Down);
  }
  QTest::keyClick(view.window, Qt::Key_Return);
  ASSERT_TRUE(QTest::qWaitFor([&] { return tasks->hasPrompt(); }));
  ASSERT_EQ(tasks->promptKind(), TaskManager::PromptKind::PermanentDeleteConfirm);
  tasks->respondToTrashConfirm(false, tasks->promptId());
  EXPECT_FALSE(QFile::exists(source));
  ASSERT_TRUE(selectFixture());
  QTest::keyClick(view.window, Qt::Key_Menu);
  ASSERT_TRUE(QTest::qWaitFor(active));
  QTest::keyClick(view.window, Qt::Key_Down);
  QTest::keyClick(view.window, Qt::Key_Return);
  EXPECT_TRUE(QTest::qWaitFor([&] { return !tasks->busy() && QFile::exists(source); }));
}

TEST(ContextMenu, ScrolledTrashTargetsClickedRowAtPointer) {
  const SeededUserDirs seeded(0);
  PlacesWindow view;
  ASSERT_TRUE(view.start());
  const auto cancel = std::make_shared<std::atomic_bool>(false);
  for (int index = 0; index < 24; ++index) {
    const auto path = files_test::writeFile(view.dir, QStringLiteral("entry-%1").arg(index));
    ASSERT_TRUE(TrashService::trashEntry(path, cancel).complete());
  }
  view.controller.open("trash:/");
  auto* list = view.window->findChild<QQuickItem*>("trashEntries");
  auto* menu = view.window->findChild<QObject*>("trashEntryContextMenu");
  ASSERT_NE(list, nullptr);
  ASSERT_NE(menu, nullptr);
  ASSERT_TRUE(
      QTest::qWaitFor([&] { return !view.controller.tasks()->trashScanning() && itemAtIndex(list, 0) != nullptr; }));
  const auto height = itemAtIndex(list, 0)->height();
  ASSERT_GT(height, 0);
  const int row = 13;
  list->setProperty("contentY", height * row);
  ASSERT_TRUE(QTest::qWaitFor([&] { return itemAtIndex(list, row) != nullptr; }));
  const auto point = itemAtIndex(list, row)->mapToScene({100, height / 2}).toPoint();
  ASSERT_TRUE(list->contains(list->mapFromScene(point)));
  QTest::mouseClick(view.window, Qt::RightButton, Qt::NoModifier, point);
  ASSERT_TRUE(QTest::qWaitFor([&] { return view.window->property("contextMenuVisible").toBool(); }));
  EXPECT_EQ(list->property("currentIndex").toInt(), row);
  ASSERT_TRUE(menu->property("visible").toBool());
  EXPECT_NEAR(menu->property("x").toReal(), point.x(), 1);
  EXPECT_NEAR(menu->property("y").toReal(), point.y(), 1);
}

TEST(PlacesWindow, BookmarkKeyboardMenuAndCancelRestoreSidebar) {
  const SeededUserDirs seeded(0);
  ASSERT_TRUE(QDir(seeded.data_home.path()).mkpath("holonight/holonight-files"));
  files_test::writeFile(seeded.data_home, "holonight/holonight-files/places.toml",
                        "version=1\n[[bookmarks]]\npath='/missing'\n[[bookmarks]]\npath='/second'\n");
  PlacesWindow view;
  ASSERT_TRUE(view.start());
  ASSERT_TRUE(QTest::qWaitFor([&] { return view.controller.places()->rowCount() == 4; }));
  view.sidebar->forceActiveFocus();
  QTest::keyClick(view.window, Qt::Key_Down);
  ASSERT_EQ(view.places->property("currentIndex").toInt(), 1);
  auto* dialog = view.window->findChild<QObject*>("bookmarkDialog");
  ASSERT_NE(dialog, nullptr);
  for (auto key : {Qt::Key_Menu, Qt::Key_F10}) {
    QTest::keyClick(view.window, key, key == Qt::Key_F10 ? Qt::ShiftModifier : Qt::NoModifier);
    ASSERT_TRUE(QTest::qWaitFor([&] { return view.window->property("contextMenuVisible").toBool(); }));
    QTest::keyClick(view.window, Qt::Key_Down);
    QTest::keyClick(view.window, Qt::Key_Return);
    ASSERT_TRUE(QTest::qWaitFor([&] { return dialog->property("visible").toBool(); }));
    EXPECT_TRUE(view.window->findChild<QQuickItem*>("bookmarkPath")->property("readOnly").toBool());
    QTest::keyClick(view.window, Qt::Key_Escape);
    ASSERT_TRUE(QTest::qWaitFor(
        [&] { return view.sidebar->hasActiveFocus() && !view.window->property("contextMenuVisible").toBool(); }));
  }
  auto* editor = view.controller.places()->bookmarks();
  ASSERT_TRUE(editor->begin(editor->generation(), "/missing", BookmarkEditor::Action::MoveDown, {}));
  ASSERT_TRUE(QTest::qWaitFor([&] { return !editor->busy() && view.places->property("currentIndex").toInt() == 2; }));
  EXPECT_EQ(view.row()->property("path").toString(), "/missing");
}
