#include "icon_image_provider.h"

#include "directory_fixtures.h"
#include "icon_image_provider_test_access.h"
#include "icon_theme_fixtures.h"

#include <QColor>
#include <QDir>
#include <QIcon>
#include <QImage>
#include <QScopeGuard>
#include <QTemporaryDir>

#include <atomic>
#include <gtest/gtest.h>
#include <tuple>

using files_test::fixturePattern;
using files_test::scopedIconTheme;
using files_test::writeTinyTheme;

namespace {
std::atomic_int& iconWarningCount() {
  static std::atomic_int count{0};
  return count;
}

void countIconWarnings(QtMsgType type, const QMessageLogContext& /*context*/, const QString& /*message*/) {
  if (type == QtWarningMsg || type == QtCriticalMsg || type == QtFatalMsg) {
    iconWarningCount().fetch_add(1);
  }
}

}  // namespace

TEST(IconImageProvider, UnresolvableChainReturnsNullAndLeavesSizeUnset) {
  QTemporaryDir empty(fixturePattern("icon-empty-theme"));
  ASSERT_TRUE(empty.isValid());
  const auto restore = scopedIconTheme({empty.path()}, QStringLiteral("nonexistent-test-theme"));
  IconImageProvider provider;
  QSize size(-7, -7);
  const auto pixmap = provider.requestPixmap("unknown-icon-name/another-unknown-name", &size, QSize(128, 128));
  EXPECT_TRUE(pixmap.isNull());
  EXPECT_EQ(size, QSize(-7, -7));
}

TEST(IconImageProvider, NoInstalledThemeResolvesNeitherFolderNorGenericFile) {
  // REQ-F-016's bare-container case: with no theme reachable, the provider must fail so QML shows
  // the bundled glyphs, never substitute something of its own.
  QTemporaryDir empty(fixturePattern("icon-empty-theme"));
  ASSERT_TRUE(empty.isValid());
  const auto restore = scopedIconTheme({empty.path()}, QStringLiteral("nonexistent-test-theme"));
  IconImageProvider provider;
  EXPECT_TRUE(provider.requestPixmap("folder/inode-directory", nullptr, QSize(20, 20)).isNull());
  EXPECT_TRUE(provider.requestPixmap("application-x-generic", nullptr, QSize(20, 20)).isNull());
}

TEST(IconImageProvider, ThemeHitIsRenderedAtTheRequestedPhysicalSize) {
  QTemporaryDir root(fixturePattern("icon-tiny-theme"));
  ASSERT_TRUE(root.isValid());
  ASSERT_TRUE(writeTinyTheme(root));
  const auto restore = scopedIconTheme({root.path()}, QStringLiteral("tiny-test-theme"));
  IconImageProvider provider;
  QSize size;
  // 20 logical px at 1.5x: Qt Quick asks for 30 physical px; a 16 px theme PNG must not be returned
  // undersized, and the first missing candidate must fall through to the next one.
  const auto pixmap = provider.requestPixmap("not-in-this-theme/folder", &size, QSize(30, 30));
  ASSERT_FALSE(pixmap.isNull());
  EXPECT_EQ(pixmap.size(), QSize(30, 30));
  EXPECT_EQ(size, QSize(30, 30));
  EXPECT_DOUBLE_EQ(pixmap.devicePixelRatio(), 1.0);
}

TEST(IconImageProvider, LogicalSizeSelectsArtworkAtEachDisplayScale) {
  QTemporaryDir root(fixturePattern("icon-scaled-theme"));
  ASSERT_TRUE(root.isValid());
  const QDir theme(root.filePath("scaled-test-theme"));
  struct Variant {
    const char* directory;
    int logicalSize;
    int scale;
    Qt::GlobalColor color;
  };
  const Variant variants[] = {
      {"16", 16, 1, Qt::gray},    {"16@2", 16, 2, Qt::darkGray}, {"20@2", 20, 2, Qt::black},
      {"24@3", 24, 3, Qt::white}, {"32", 32, 1, Qt::blue},       {"64", 64, 1, Qt::green},
  };
  QByteArray metadata =
      "[Icon Theme]\nName=scaled-test-theme\nDirectories=16,32,64\n"
      "ScaledDirectories=16@2,20@2,24@3\n";
  for (const auto& [directory, logicalSize, scale, color] : variants) {
    ASSERT_TRUE(theme.mkpath(directory));
    metadata += QByteArray("\n[") + directory + "]\nSize=" + QByteArray::number(logicalSize) +
                "\nType=Fixed\nScale=" + QByteArray::number(scale) + '\n';
    QImage image(logicalSize * scale, logicalSize * scale, QImage::Format_ARGB32);
    for (const auto& [name, listColor, gridColor] : {
             std::tuple{"folder", Qt::blue, Qt::green},
             std::tuple{"folder-documents", Qt::cyan, Qt::yellow},
             std::tuple{"text-plain", Qt::magenta, Qt::red},
         }) {
      image.fill(logicalSize == 32 ? listColor : logicalSize == 64 ? gridColor : color);
      ASSERT_TRUE(image.save(theme.filePath(QString::fromLatin1(directory) + '/' + name + ".png")));
    }
  }
  QFile index(theme.filePath("index.theme"));
  ASSERT_TRUE(index.open(QIODevice::WriteOnly));
  ASSERT_EQ(index.write(metadata), metadata.size());
  index.close();

  const auto restore = scopedIconTheme({root.path()}, QStringLiteral("scaled-test-theme"));
  IconImageProvider provider;
  const auto check = [&](const QString& chain, int physical, int logical, Qt::GlobalColor color) {
    SCOPED_TRACE(qPrintable(QStringLiteral("%1 at %2 logical / %3 physical").arg(chain).arg(logical).arg(physical)));
    const QSize pixels(physical, physical);
    QSize size;
    const auto id = chain + QStringLiteral("?revision=1&logicalSize=") + QString::number(logical);
    const QPixmap pixmap = provider.requestPixmap(id, &size, pixels);
    ASSERT_FALSE(pixmap.isNull());
    EXPECT_EQ(pixmap.size(), pixels);
    EXPECT_EQ(size, pixels);
    EXPECT_DOUBLE_EQ(pixmap.devicePixelRatio(), 1.0);
    EXPECT_EQ(pixmap.toImage().pixelColor(physical / 2, physical / 2), QColor(color));
  };
  for (const qreal scale : {1.0, 1.25, 2.0}) {
    check("folder/inode-directory", qRound(32 * scale), 32, Qt::blue);
    check("folder-documents/folder/inode-directory", qRound(32 * scale), 32, Qt::cyan);
    check("text-plain/application-x-generic", qRound(32 * scale), 32, Qt::magenta);
    check("folder/inode-directory", qRound(64 * scale), 64, Qt::green);
    check("folder-documents/folder/inode-directory", qRound(64 * scale), 64, Qt::yellow);
    check("text-plain/application-x-generic", qRound(64 * scale), 64, Qt::red);
    // At 200%, Places and the 100% list share the same candidate and physical size.
    check("folder-documents", qRound(16 * scale), 16, scale == 2.0 ? Qt::darkGray : Qt::gray);
  }
}

TEST(IconImageProvider, RepeatedRequestsAreServedFromCache) {
  QTemporaryDir root(fixturePattern("icon-tiny-theme"));
  ASSERT_TRUE(root.isValid());
  ASSERT_TRUE(writeTinyTheme(root));
  const auto restore = scopedIconTheme({root.path()}, QStringLiteral("tiny-test-theme"));
  IconImageProvider provider;
  // 1000 rows sharing three distinct chains: one theme lookup per distinct (name, size), hit or miss.
  for (int row = 0; row < 1000; ++row) {
    provider.requestPixmap("folder", nullptr, QSize(20, 20));
    provider.requestPixmap("text-x-python/application-x-generic", nullptr, QSize(20, 20));
    provider.requestPixmap("image-jpeg/application-x-generic", nullptr, QSize(20, 20));
  }
  EXPECT_EQ(IconImageProviderTestAccess::themeLookupCount(provider), 4);
  // The preview pane's 128 px request is a distinct cache entry.
  EXPECT_FALSE(provider.requestPixmap("folder", nullptr, QSize(128, 128)).isNull());
  EXPECT_EQ(IconImageProviderTestAccess::themeLookupCount(provider), 5);
}

TEST(IconImageProvider, MissingAndMalformedChainsStayNullAndReuseCachedMisses) {
  QTemporaryDir empty(fixturePattern("icon-empty-theme"));
  ASSERT_TRUE(empty.isValid());
  const auto restore = scopedIconTheme({empty.path()}, QStringLiteral("nonexistent-test-theme"));
  IconImageProvider provider;
  for (int row = 0; row < 500; ++row) {
    EXPECT_TRUE(provider.requestPixmap("text-plain/application-x-generic", nullptr, QSize(20, 20)).isNull());
    EXPECT_TRUE(provider.requestPixmap("folder/inode-directory", nullptr, QSize(20, 20)).isNull());
  }
  EXPECT_TRUE(provider.requestPixmap("", nullptr, QSize()).isNull());
  EXPECT_TRUE(provider.requestPixmap("///", nullptr, QSize(-1, -1)).isNull());
  // Equivalent malformed URLs have the same candidate chain; misses stay cached across rows.
  EXPECT_TRUE(provider.requestPixmap("/folder//inode-directory/", nullptr, QSize(20, 20)).isNull());
  EXPECT_EQ(IconImageProviderTestAccess::themeLookupCount(provider), 4);
}

// named-folder-icons REQ-F-007: repeated named chains must reuse both successful and failed lookups,
// without adding warnings for each row. Exercise a missing named icon with and without a folder fallback.
TEST(IconImageProvider, RepeatedNamedFolderRequestsDoNotInflateLookupsOrWarnings) {
  for (const bool hasFolder : {false, true}) {
    SCOPED_TRACE(hasFolder ? "folder-only theme" : "empty theme");
    QTemporaryDir root(fixturePattern("icon-named-folder-cache"));
    ASSERT_TRUE(root.isValid());
    if (hasFolder) {
      ASSERT_TRUE(writeTinyTheme(root));
    }
    const auto restore = scopedIconTheme(
        {root.path()}, hasFolder ? QStringLiteral("tiny-test-theme") : QStringLiteral("nonexistent-test-theme"));
    IconImageProvider provider;
    iconWarningCount().store(0);
    const auto previousHandler = qInstallMessageHandler(countIconWarnings);
    const auto restoreHandler = qScopeGuard([previousHandler] { qInstallMessageHandler(previousHandler); });
    const QString chain = QStringLiteral("folder-documents/folder/inode-directory");
    const QSize extent(20, 20);
    EXPECT_EQ(provider.requestPixmap(chain, nullptr, extent).isNull(), !hasFolder);
    const int firstLookupCount = IconImageProviderTestAccess::themeLookupCount(provider);
    EXPECT_GT(firstLookupCount, 0);
    if (!hasFolder) {
      EXPECT_EQ(firstLookupCount, 3);
    }
    for (int row = 1; row < 100; ++row) {
      EXPECT_EQ(provider.requestPixmap(chain, nullptr, extent).isNull(), !hasFolder);
    }
    EXPECT_EQ(IconImageProviderTestAccess::themeLookupCount(provider), firstLookupCount);
    EXPECT_EQ(iconWarningCount().load(), 0);
  }
}

TEST(IconImageProvider, RevisionAndThemeContextInvalidateHitsAndMisses) {
  QTemporaryDir root(fixturePattern("icon-tiny-theme"));
  ASSERT_TRUE(writeTinyTheme(root));
  const auto restore = scopedIconTheme({root.path()}, QStringLiteral("tiny-test-theme"));
  IconImageProvider provider;
  auto request = [&](const QString& revision) {
    EXPECT_FALSE(provider.requestPixmap("absent/folder?revision=" + revision, nullptr, QSize(30, 30)).isNull());
  };
  request("1");
  request("1");
  EXPECT_EQ(IconImageProviderTestAccess::themeLookupCount(provider), 2);
  request("2");
  EXPECT_EQ(IconImageProviderTestAccess::themeLookupCount(provider), 4);
  QIcon::setFallbackThemeName("different-fallback");
  request("2");
  EXPECT_EQ(IconImageProviderTestAccess::themeLookupCount(provider), 6);
  QIcon::setThemeSearchPaths({root.path(), root.filePath("extra")});
  request("2");
  EXPECT_EQ(IconImageProviderTestAccess::themeLookupCount(provider), 8);
  QIcon::setThemeName("another-theme");
  QIcon::setFallbackThemeName("tiny-test-theme");
  request("2");
  EXPECT_EQ(IconImageProviderTestAccess::themeLookupCount(provider), 10);
  request("1");
  EXPECT_EQ(IconImageProviderTestAccess::themeLookupCount(provider), 12);
}
