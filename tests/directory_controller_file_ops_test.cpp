#include "directory_controller.h"
#include "directory_fixtures.h"
#include "native_operation_path.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <fcntl.h>
#include <gtest/gtest.h>
#include <unistd.h>

using files_test::fixturePattern;
using files_test::ScopedXdgDataHome;
using files_test::writeFile;

namespace {
bool settled(const DirectoryController& controller) {
  return QTest::qWaitFor([&] { return !controller.scanning(); });
}
bool taskIdle(DirectoryController& controller) {
  return QTest::qWaitFor([&] { return !controller.tasks()->busy(); });
}
}  // namespace

TEST(DirectoryControllerFileOps, YyYanksCursorItemAndPPastesCopyIntoDestination) {
  QTemporaryDir src(fixturePattern("dc-yy-src"));
  QTemporaryDir dst(fixturePattern("dc-yy-dst"));
  ASSERT_TRUE(src.isValid() && dst.isValid());
  writeFile(src, "a.txt", "payload");
  DirectoryController controller;
  controller.open(src.path());
  ASSERT_TRUE(settled(controller));
  ASSERT_TRUE(controller.handleKey("j"));
  EXPECT_TRUE(controller.handleKey("y"));
  EXPECT_TRUE(controller.handleKey("y"));
  controller.open(dst.path());
  ASSERT_TRUE(settled(controller));
  EXPECT_TRUE(controller.handleKey("p"));
  ASSERT_TRUE(taskIdle(controller));
  EXPECT_TRUE(QFile::exists(dst.filePath("a.txt")));
  EXPECT_TRUE(QFile::exists(src.filePath("a.txt")));  // copy: original remains
}

TEST(DirectoryControllerFileOps, DdCutsCursorItemAndPPastesMoveRemovingOriginal) {
  QTemporaryDir src(fixturePattern("dc-dd-src"));
  QTemporaryDir dst(fixturePattern("dc-dd-dst"));
  ASSERT_TRUE(src.isValid() && dst.isValid());
  writeFile(src, "a.txt");
  DirectoryController controller;
  controller.open(src.path());
  ASSERT_TRUE(settled(controller));
  ASSERT_TRUE(controller.handleKey("j"));
  EXPECT_TRUE(controller.handleKey("d"));
  EXPECT_TRUE(controller.handleKey("d"));
  controller.open(dst.path());
  ASSERT_TRUE(settled(controller));
  EXPECT_TRUE(controller.handleKey("p"));
  ASSERT_TRUE(taskIdle(controller));
  EXPECT_TRUE(QFile::exists(dst.filePath("a.txt")));
  EXPECT_FALSE(QFile::exists(src.filePath("a.txt")));
  // REQ-F-008: register is cleared synchronously with the paste — a second p is a no-op.
  EXPECT_TRUE(controller.handleKey("p"));
  ASSERT_TRUE(taskIdle(controller));
}

TEST(DirectoryControllerFileOps, PastePlacesIntoCurrentDirectoryNotCursorSubdirectory) {
  QTemporaryDir src(fixturePattern("dc-paste-dest-src"));
  QTemporaryDir dst(fixturePattern("dc-paste-dest-dst"));
  ASSERT_TRUE(src.isValid() && dst.isValid());
  writeFile(src, "a.txt");
  QDir(dst.path()).mkdir("subdir");
  DirectoryController controller;
  controller.open(src.path());
  ASSERT_TRUE(settled(controller));
  ASSERT_TRUE(controller.handleKey("j"));
  EXPECT_TRUE(controller.handleKey("y"));
  EXPECT_TRUE(controller.handleKey("y"));
  controller.open(dst.path());
  ASSERT_TRUE(settled(controller));
  // Position the cursor on "subdir" (first entry, since it's the only one and dirs sort first).
  EXPECT_TRUE(controller.handleKey("p"));
  ASSERT_TRUE(taskIdle(controller));
  EXPECT_TRUE(QFile::exists(dst.filePath("a.txt")));          // pasted into dst itself
  EXPECT_FALSE(QFile::exists(dst.filePath("subdir/a.txt")));  // never into the subdirectory
}

TEST(DirectoryControllerFileOps, VisualYCopiesSelectionAndExitsToNormal) {
  QTemporaryDir src(fixturePattern("dc-visual-y-src"));
  QTemporaryDir dst(fixturePattern("dc-visual-y-dst"));
  ASSERT_TRUE(src.isValid() && dst.isValid());
  writeFile(src, "a.txt");
  writeFile(src, "b.txt");
  writeFile(src, "c.txt");
  DirectoryController controller;
  controller.open(src.path());
  ASSERT_TRUE(settled(controller));
  EXPECT_TRUE(controller.handleKey("v"));
  EXPECT_TRUE(controller.handleKey("j"));
  EXPECT_EQ(controller.vim()->selectedCount(), 2);
  EXPECT_TRUE(controller.handleKey("y"));
  EXPECT_EQ(controller.vim()->currentMode(), VimModeController::Mode::Normal);
  controller.open(dst.path());
  ASSERT_TRUE(settled(controller));
  EXPECT_TRUE(controller.handleKey("p"));
  ASSERT_TRUE(taskIdle(controller));
  EXPECT_TRUE(QFile::exists(dst.filePath("a.txt")));
  EXPECT_TRUE(QFile::exists(dst.filePath("b.txt")));
  EXPECT_TRUE(QFile::exists(src.filePath("a.txt")));
  EXPECT_TRUE(QFile::exists(src.filePath("b.txt")));
}

TEST(DirectoryControllerFileOps, VisualDCutsSelectionAndExitsToNormal) {
  QTemporaryDir src(fixturePattern("dc-visual-d-src"));
  QTemporaryDir dst(fixturePattern("dc-visual-d-dst"));
  ASSERT_TRUE(src.isValid() && dst.isValid());
  writeFile(src, "a.txt");
  writeFile(src, "b.txt");
  DirectoryController controller;
  controller.open(src.path());
  ASSERT_TRUE(settled(controller));
  EXPECT_TRUE(controller.handleKey("v"));
  EXPECT_TRUE(controller.handleKey("j"));
  EXPECT_TRUE(controller.handleKey("d"));
  EXPECT_EQ(controller.vim()->currentMode(), VimModeController::Mode::Normal);
  controller.open(dst.path());
  ASSERT_TRUE(settled(controller));
  EXPECT_TRUE(controller.handleKey("p"));
  ASSERT_TRUE(taskIdle(controller));
  EXPECT_TRUE(QFile::exists(dst.filePath("a.txt")));
  EXPECT_TRUE(QFile::exists(dst.filePath("b.txt")));
  EXPECT_FALSE(QFile::exists(src.filePath("a.txt")));
  EXPECT_FALSE(QFile::exists(src.filePath("b.txt")));
}

TEST(DirectoryControllerFileOps, RegisterOverwriteReplacesPreviousContents) {
  QTemporaryDir src(fixturePattern("dc-register-overwrite"));
  ASSERT_TRUE(src.isValid());
  writeFile(src, "a.txt");
  writeFile(src, "b.txt");
  DirectoryController controller;
  controller.open(src.path());
  ASSERT_TRUE(settled(controller));
  ASSERT_TRUE(controller.handleKey("j"));
  EXPECT_TRUE(controller.handleKey("y"));
  EXPECT_TRUE(controller.handleKey("y"));  // yy on "a.txt"
  EXPECT_TRUE(controller.handleKey("j"));
  EXPECT_TRUE(controller.handleKey("y"));
  EXPECT_TRUE(controller.handleKey("y"));  // yy on "b.txt", no paste in between
  QTemporaryDir dst(fixturePattern("dc-register-overwrite-dst"));
  ASSERT_TRUE(dst.isValid());
  controller.open(dst.path());
  ASSERT_TRUE(settled(controller));
  EXPECT_TRUE(controller.handleKey("p"));
  ASSERT_TRUE(taskIdle(controller));
  EXPECT_FALSE(QFile::exists(dst.filePath("a.txt")));
  EXPECT_TRUE(QFile::exists(dst.filePath("b.txt")));
}

TEST(DirectoryControllerFileOps, RegisterPersistsAcrossNavigation) {
  QTemporaryDir src(fixturePattern("dc-register-persist-src"));
  QTemporaryDir other(fixturePattern("dc-register-persist-other"));
  QTemporaryDir dst(fixturePattern("dc-register-persist-dst"));
  ASSERT_TRUE(src.isValid() && other.isValid() && dst.isValid());
  writeFile(src, "a.txt");
  DirectoryController controller;
  controller.open(src.path());
  ASSERT_TRUE(settled(controller));
  ASSERT_TRUE(controller.handleKey("j"));
  EXPECT_TRUE(controller.handleKey("y"));
  EXPECT_TRUE(controller.handleKey("y"));
  controller.open(other.path());
  ASSERT_TRUE(settled(controller));
  controller.toggleHidden();
  controller.open(dst.path());
  ASSERT_TRUE(settled(controller));
  EXPECT_TRUE(controller.handleKey("p"));
  ASSERT_TRUE(taskIdle(controller));
  EXPECT_TRUE(QFile::exists(dst.filePath("a.txt")));
}

TEST(DirectoryControllerFileOps, StrayKeyBetweenYPressesPreventsFalseChordMatch) {
  QTemporaryDir src(fixturePattern("dc-chord-hygiene-src"));
  QTemporaryDir dst(fixturePattern("dc-chord-hygiene-dst"));
  ASSERT_TRUE(src.isValid() && dst.isValid());
  writeFile(src, "a.txt");
  writeFile(src, "b.txt");
  DirectoryController controller;
  controller.open(src.path());
  ASSERT_TRUE(settled(controller));
  ASSERT_TRUE(controller.handleKey("j"));
  EXPECT_TRUE(controller.handleKey("y"));  // arms pending_y_ on "a.txt" (row 1)
  EXPECT_TRUE(controller.handleKey("j"));  // unrelated key: must clear pending_y_, moves to row 2
  EXPECT_TRUE(controller.handleKey("y"));  // a fresh chord start, not a false match with the first "y"
  EXPECT_TRUE(controller.handleKey("y"));  // completes on the *current* cursor row: "b.txt"
  controller.open(dst.path());
  ASSERT_TRUE(settled(controller));
  EXPECT_TRUE(controller.handleKey("p"));
  ASSERT_TRUE(taskIdle(controller));
  EXPECT_FALSE(QFile::exists(dst.filePath("a.txt")));
  EXPECT_TRUE(QFile::exists(dst.filePath("b.txt")));
}

TEST(DirectoryControllerFileOps, DInNormalRequestsTrashConfirmationForCursorItem) {
  QTemporaryDir home(fixturePattern("dc-trash-normal-home"));
  QTemporaryDir src(fixturePattern("dc-trash-normal-src"));
  ASSERT_TRUE(home.isValid() && src.isValid());
  const ScopedXdgDataHome guard(home.path());
  writeFile(src, "a.txt");
  DirectoryController controller;
  controller.open(src.path());
  ASSERT_TRUE(settled(controller));
  ASSERT_TRUE(controller.handleKey("j"));
  EXPECT_TRUE(controller.handleKey("D"));
  ASSERT_TRUE(controller.tasks()->hasPrompt());
  EXPECT_EQ(controller.tasks()->promptKind(), TaskManager::PromptKind::TrashConfirm);
  EXPECT_TRUE(controller.handleKey("y"));
  ASSERT_TRUE(taskIdle(controller));
  EXPECT_FALSE(QFile::exists(src.filePath("a.txt")));
}

TEST(DirectoryControllerFileOps, DInNormalDeclineLeavesFileInPlace) {
  QTemporaryDir home(fixturePattern("dc-trash-decline-home"));
  QTemporaryDir src(fixturePattern("dc-trash-decline-src"));
  ASSERT_TRUE(home.isValid() && src.isValid());
  const ScopedXdgDataHome guard(home.path());
  writeFile(src, "a.txt");
  DirectoryController controller;
  controller.open(src.path());
  ASSERT_TRUE(settled(controller));
  ASSERT_TRUE(controller.handleKey("j"));
  EXPECT_TRUE(controller.handleKey("D"));
  EXPECT_TRUE(controller.handleKey("n"));
  EXPECT_FALSE(controller.tasks()->hasPrompt());
  EXPECT_TRUE(QFile::exists(src.filePath("a.txt")));
}

TEST(DirectoryControllerFileOps, VisualDTrashesEntireSelectionAfterOneConfirmation) {
  QTemporaryDir home(fixturePattern("dc-trash-visual-home"));
  QTemporaryDir src(fixturePattern("dc-trash-visual-src"));
  ASSERT_TRUE(home.isValid() && src.isValid());
  const ScopedXdgDataHome guard(home.path());
  writeFile(src, "a.txt");
  writeFile(src, "b.txt");
  writeFile(src, "c.txt");
  DirectoryController controller;
  controller.open(src.path());
  ASSERT_TRUE(settled(controller));
  EXPECT_TRUE(controller.handleKey("v"));
  EXPECT_TRUE(controller.handleKey("j"));
  EXPECT_TRUE(controller.handleKey("j"));
  EXPECT_TRUE(controller.handleKey("D"));
  EXPECT_EQ(controller.vim()->currentMode(), VimModeController::Mode::Normal);
  ASSERT_TRUE(controller.tasks()->hasPrompt());
  EXPECT_EQ(controller.tasks()->trashConfirmCount(), 3);
  EXPECT_TRUE(controller.handleKey("y"));
  ASSERT_TRUE(taskIdle(controller));
  for (const auto* name : {"a.txt", "b.txt", "c.txt"}) {
    EXPECT_FALSE(QFile::exists(src.filePath(name)));
  }
}

TEST(DirectoryControllerFileOps, PromptCapturesKeysExclusivelyUntilResolved) {
  QTemporaryDir src(fixturePattern("dc-prompt-conflict-src"));
  QTemporaryDir dst(fixturePattern("dc-prompt-conflict-dst"));
  ASSERT_TRUE(src.isValid() && dst.isValid());
  writeFile(src, "file.txt", "NEW");
  writeFile(dst, "file.txt", "OLD");
  DirectoryController controller;
  controller.open(src.path());
  ASSERT_TRUE(settled(controller));
  ASSERT_TRUE(controller.handleKey("j"));
  EXPECT_TRUE(controller.handleKey("y"));
  EXPECT_TRUE(controller.handleKey("y"));
  controller.open(dst.path());
  ASSERT_TRUE(settled(controller));
  EXPECT_TRUE(controller.handleKey("p"));
  ASSERT_TRUE(QTest::qWaitFor([&] { return controller.tasks()->hasPrompt(); }));
  // Ordinary navigation keys are captured (swallowed), not routed to the listing, while the
  // conflict prompt is open.
  const int cursorBefore = controller.cursorRow();
  EXPECT_TRUE(controller.handleKey("j"));
  EXPECT_EQ(controller.cursorRow(), cursorBefore);
  EXPECT_TRUE(controller.handleKey("x"));  // not one of s/o/r/c: swallowed, no effect on the task
  EXPECT_TRUE(controller.tasks()->hasPrompt());
  EXPECT_TRUE(controller.handleKey("o"));  // now resolve as overwrite
  ASSERT_TRUE(taskIdle(controller));
  QFile destFile(dst.filePath("file.txt"));
  ASSERT_TRUE(destFile.open(QIODevice::ReadOnly));
  EXPECT_EQ(destFile.readAll(), QByteArray("NEW"));
}

TEST(DirectoryControllerFileOps, EscapeDuringPromptDeclinesLikeAnyOtherKey) {
  QTemporaryDir home(fixturePattern("dc-prompt-escape-home"));
  QTemporaryDir src(fixturePattern("dc-prompt-escape-src"));
  ASSERT_TRUE(home.isValid() && src.isValid());
  const ScopedXdgDataHome guard(home.path());
  writeFile(src, "a.txt");
  DirectoryController controller;
  controller.open(src.path());
  ASSERT_TRUE(settled(controller));
  ASSERT_TRUE(controller.handleKey("j"));
  EXPECT_TRUE(controller.handleKey("D"));
  ASSERT_TRUE(controller.tasks()->hasPrompt());
  EXPECT_TRUE(controller.handleKey("Escape"));  // REQ-C-008: not special-cased, declines like "n"
  EXPECT_FALSE(controller.tasks()->hasPrompt());
  EXPECT_TRUE(QFile::exists(src.filePath("a.txt")));
}

TEST(DirectoryControllerFileOps, YankInterruptsPendingCutChord) {
  QTemporaryDir src(fixturePattern("dc-interrupted-cut-src"));
  QTemporaryDir dst(fixturePattern("dc-interrupted-cut-dst"));
  ASSERT_TRUE(src.isValid() && dst.isValid());
  ASSERT_FALSE(writeFile(src, "a.txt").isEmpty());
  DirectoryController controller;
  controller.open(src.path());
  ASSERT_TRUE(settled(controller));
  EXPECT_TRUE(controller.handleKey("d"));
  EXPECT_TRUE(controller.handleKey("y"));
  EXPECT_TRUE(controller.handleKey("d"));
  controller.open(dst.path());
  ASSERT_TRUE(settled(controller));
  EXPECT_TRUE(controller.handleKey("p"));
  ASSERT_TRUE(taskIdle(controller));
  EXPECT_TRUE(QFile::exists(src.filePath("a.txt")));
  EXPECT_FALSE(QFile::exists(dst.filePath("a.txt")));
}

TEST(DirectoryControllerFileOps, FinderRefreshesOverlappingRootsAfterCopyMoveAndTrash) {
  QTemporaryDir root(fixturePattern("finder-operations"));
  QTemporaryDir data(fixturePattern("finder-trash"));
  const ScopedXdgDataHome guard(data.path());
  ASSERT_TRUE(QDir(root.path()).mkpath("source"));
  ASSERT_TRUE(QDir(root.path()).mkpath("destination"));
  const auto source = root.filePath("source/needle.txt");
  QFile file(source);
  ASSERT_TRUE(file.open(QIODevice::WriteOnly));
  file.close();
  DirectoryController controller;
  // Watch a different directory: task completion must invalidate search independently.
  controller.open(data.path());
  ASSERT_TRUE(settled(controller));
  controller.finder()->start(root.path(), false);
  controller.finder()->setQuery("needle");
  ASSERT_TRUE(QTest::qWaitFor([&] { return controller.finder()->rowCount() == 1; }, 5000));
  controller.tasks()->enqueueCopy({source}, root.filePath("destination"));
  ASSERT_TRUE(taskIdle(controller));
  ASSERT_TRUE(QTest::qWaitFor([&] { return controller.finder()->rowCount() == 2; }, 5000));
  controller.tasks()->requestTrashConfirmation({root.filePath("destination/needle.txt")});
  controller.tasks()->respondToTrashConfirm(true, controller.tasks()->promptId());
  ASSERT_TRUE(taskIdle(controller));
  ASSERT_TRUE(QTest::qWaitFor([&] { return controller.finder()->rowCount() == 1; }, 5000));
  controller.tasks()->enqueueMove({source}, root.filePath("destination"));
  ASSERT_TRUE(taskIdle(controller));
  ASSERT_TRUE(QTest::qWaitFor(
      [&] {
        return controller.finder()->rowCount() == 1 &&
               controller.finder()->pathAt(0) == root.filePath("destination/needle.txt");
      },
      5000));
}

TEST(DirectoryControllerFileOps, FinderRefreshesAfterInlineCreateRenameAndExternalWatchChange) {
  QTemporaryDir root(fixturePattern("finder-inline"));
  DirectoryController controller;
  controller.open(root.path());
  ASSERT_TRUE(settled(controller));
  controller.finder()->start(root.path(), false);
  controller.finder()->setQuery("needle");
  ASSERT_TRUE(QTest::qWaitFor([&] { return !controller.finder()->scanning(); }, 5000));
  ASSERT_TRUE(controller.handleKey("o"));
  controller.updateInsertText("needle.txt");
  controller.commitInsertEditing();
  ASSERT_TRUE(QTest::qWaitFor([&] { return controller.finder()->rowCount() == 1; }, 5000));
  ASSERT_TRUE(settled(controller));
  ASSERT_TRUE(controller.handleKey("g"));
  ASSERT_TRUE(controller.handleKey("g"));
  ASSERT_TRUE(controller.handleKey("j"));
  ASSERT_TRUE(controller.handleKey("i"));
  controller.updateInsertText("needle-renamed.txt");
  controller.commitInsertEditing();
  ASSERT_TRUE(
      QTest::qWaitFor([&] { return controller.finder()->pathAt(0) == root.filePath("needle-renamed.txt"); }, 5000));
  ASSERT_FALSE(writeFile(root, "needle-external.txt").isEmpty());
  ASSERT_TRUE(QTest::qWaitFor([&] { return controller.finder()->rowCount() == 2; }, 5000));
}

TEST(DirectoryControllerFileOps, PointerMarksCopyExactNativeNamesAndSkipParent) {
  QTemporaryDir src;
  QTemporaryDir dst;
  ASSERT_TRUE(src.isValid() && dst.isValid());
  const QByteArray first = QByteArray("same-") + static_cast<char>(0xff);
  const QByteArray second = QByteArray("same-") + static_cast<char>(0xfe);
  for (const auto& name : {first, second}) {
    const auto path = QFile::encodeName(src.path()) + '/' + name;
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
    const int descriptor = ::open(path.constData(), O_CREAT | O_WRONLY | O_EXCL, 0600);
    ASSERT_GE(descriptor, 0);
    ASSERT_EQ(::close(descriptor), 0);
  }
  writeFile(src, "other");
  DirectoryController controller;
  controller.open(src.path());
  ASSERT_TRUE(settled(controller));
  int firstRow = -1;
  int secondRow = -1;
  for (int row = 0; row < controller.listing()->rowCount(); ++row) {
    const auto nativePath = controller.listing()->index(row, 0).data(DirectoryModel::NativePathRole).toByteArray();
    if (nativePath.endsWith(first)) {
      firstRow = row;
    }
    if (nativePath.endsWith(second)) {
      secondRow = row;
    }
  }
  ASSERT_GE(firstRow, 0);
  ASSERT_GE(secondRow, 0);
  controller.selectEntry(firstRow);
  controller.selectEntry(secondRow, Qt::ControlModifier);
  ASSERT_EQ(controller.selection()->selectedCount(), 2);
  EXPECT_EQ(controller.vim()->currentMode(), VimModeController::Mode::Mark);
  const auto drag = controller.dragUriList(firstRow);
  EXPECT_TRUE(drag.contains("%FF"));
  EXPECT_TRUE(drag.contains("%FE"));
  EXPECT_FALSE(controller.selection()->selected().contains(QFile::encodeName(src.path())));
  ASSERT_TRUE(controller.handleKey("y"));
  controller.open(dst.path());
  ASSERT_TRUE(settled(controller));
  ASSERT_TRUE(controller.handleKey("p"));
  ASSERT_TRUE(taskIdle(controller));
  for (const auto& name : {first, second}) {
    const auto path = QFile::encodeName(dst.path()) + '/' + name;
    EXPECT_EQ(::access(path.constData(), F_OK), 0);
  }
  EXPECT_FALSE(QFile::exists(dst.filePath("other")));
}
TEST(DirectoryControllerFileOps, MarkMovementAndEscapeDoNotRouteSpaceToQuickLook) {
  QTemporaryDir src;
  writeFile(src, "one");
  writeFile(src, "two");
  DirectoryController controller;
  controller.open(src.path());
  ASSERT_TRUE(settled(controller));
  controller.selectEntry(0);
  ASSERT_TRUE(controller.handleKey("Ctrl+V"));
  ASSERT_TRUE(controller.handleKey("j"));
  EXPECT_EQ(controller.selection()->selectedCount(), 1);
  ASSERT_TRUE(controller.handleKey(" "));
  EXPECT_EQ(controller.selection()->selectedCount(), 2);
  EXPECT_FALSE(controller.quickLookOpen());
  controller.setIconView(true);
  EXPECT_TRUE(controller.iconView());
  EXPECT_EQ(controller.selection()->selectedCount(), 2);
  ASSERT_TRUE(controller.handleKey("Escape"));
  EXPECT_EQ(controller.selection()->selectedCount(), 0);
  EXPECT_EQ(controller.vim()->currentMode(), VimModeController::Mode::Normal);
}

TEST(ContextMenu, SelectionAndStaleRequests) {
  using Source = DirectoryController::ContextSource;
  using Action = DirectoryController::ContextAction;
  QTemporaryDir src(fixturePattern("context-source"));
  QTemporaryDir dst(fixturePattern("context-target"));
  for (const auto* name : {"a", "b", "c"}) {
    writeFile(src, name);
  }
  DirectoryController controller;
  controller.open(src.path());
  ASSERT_TRUE(settled(controller));
  controller.selectEntry(0);
  controller.vim()->enterVisual(0);
  controller.handleKey("ArrowDown");
  const auto selection = controller.selection()->selected();
  ASSERT_EQ(selection.size(), 2);
  const int token = controller.beginContext(Source::Entry, 0);
  ASSERT_NE(token, 0);
  EXPECT_EQ(controller.selection()->selected(), selection);
  EXPECT_EQ(controller.contextCount(), 2);
  EXPECT_TRUE(controller.invokeContextAction(token, Action::Copy));
  EXPECT_FALSE(controller.invokeContextAction(token, Action::MoveToTrash));
  controller.open(dst.path());
  ASSERT_TRUE(settled(controller));
  EXPECT_TRUE(controller.invokeContextAction(controller.beginContext(Source::Keyboard, -1), Action::Paste));
  ASSERT_TRUE(taskIdle(controller));
  EXPECT_TRUE(QFile::exists(dst.filePath("a")));
  EXPECT_TRUE(QFile::exists(dst.filePath("b")));
  EXPECT_FALSE(QFile::exists(dst.filePath("c")));
  controller.open(src.path());
  ASSERT_TRUE(settled(controller));
  controller.selectEntry(0);
  controller.handleKey("Ctrl+V");
  controller.handleKey("ArrowDown");
  const int marked = controller.beginContext(Source::Keyboard, -1);
  ASSERT_EQ(controller.cursorRow(), 0);
  EXPECT_EQ(controller.contextCount(), 1);
  const int unselected = controller.beginContext(Source::Entry, 2);
  EXPECT_EQ(controller.cursorRow(), 2);
  EXPECT_EQ(controller.vim()->selectedCount(), 0);
  EXPECT_FALSE(controller.invokeContextAction(marked, Action::Rename));
  controller.selectEntry(1);
  EXPECT_FALSE(controller.invokeContextAction(unselected, Action::MoveToTrash));
  const int old = controller.beginContext(Source::Entry, 2);
  controller.open(dst.path());
  ASSERT_TRUE(settled(controller));
  EXPECT_FALSE(controller.invokeContextAction(old, Action::MoveToTrash));
  EXPECT_FALSE(controller.tasks()->hasPrompt());
}

TEST(ContextMenu, CreationIntentRenameAndConfirmations) {
  using Source = DirectoryController::ContextSource;
  using Action = DirectoryController::ContextAction;
  QTemporaryDir dir(fixturePattern("context-edit"));
  DirectoryController controller;
  controller.open(dir.path());
  ASSERT_TRUE(settled(controller));
  const auto background = [&](Action action) {
    return controller.invokeContextAction(controller.beginContext(Source::Background, -1), action);
  };
  EXPECT_FALSE(background(Action::Paste));
  ASSERT_TRUE(background(Action::NewFolder));
  EXPECT_EQ(controller.beginContext(Source::Background, -1), 0);
  controller.updateInsertText("folder");
  controller.commitInsertEditing();
  ASSERT_TRUE(QFileInfo(dir.filePath("folder")).isDir());
  ASSERT_TRUE(settled(controller));
  ASSERT_TRUE(background(Action::NewFile));
  controller.updateInsertText("file/");
  controller.commitInsertEditing();
  EXPECT_FALSE(controller.vim()->insertValid());
  controller.updateInsertText("file");
  controller.commitInsertEditing();
  ASSERT_TRUE(QFileInfo(dir.filePath("file")).isFile());
  ASSERT_TRUE(settled(controller));
  ASSERT_TRUE(controller.invokeContextAction(controller.beginContext(Source::Entry, 1), Action::Rename));
  controller.updateInsertText("renamed");
  controller.commitInsertEditing();
  EXPECT_TRUE(QFile::exists(dir.filePath("renamed")));
  ASSERT_TRUE(settled(controller));
  ASSERT_TRUE(controller.invokeContextAction(controller.beginContext(Source::Entry, 1), Action::MoveToTrash));
  EXPECT_TRUE(controller.tasks()->hasPrompt());
  EXPECT_EQ(controller.beginContext(Source::Entry, 1), 0);
  controller.handleKey("n");
  EXPECT_TRUE(QFile::exists(dir.filePath("renamed")));
  controller.handleKey("o");
  controller.updateInsertText("keyboard/");
  controller.commitInsertEditing();
  EXPECT_TRUE(QFileInfo(dir.filePath("keyboard")).isDir());
}

TEST(ContextMenu, NativeCutAndPasteUseDisplayedDirectory) {
  using Source = DirectoryController::ContextSource;
  using Action = DirectoryController::ContextAction;
  QTemporaryDir src(fixturePattern("context-native"));
  QTemporaryDir dst(fixturePattern("context-paste"));
  ASSERT_TRUE(QDir(dst.path()).mkdir("child"));
  const QByteArray name = QByteArray("opaque-") + static_cast<char>(0xff);
  const auto from = QFile::encodeName(src.path()) + '/' + name;
  const auto destination = QFile::encodeName(dst.path()) + '/' + name;
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
  const int descriptor = ::open(from.constData(), O_CREAT | O_WRONLY | O_EXCL, 0600);
  ASSERT_GE(descriptor, 0);
  ASSERT_EQ(::close(descriptor), 0);
  const auto alias = writeFile(src, QFile::decodeName(name));
  ASSERT_FALSE(alias.isEmpty());
  DirectoryController controller;
  controller.open(src.path());
  ASSERT_TRUE(settled(controller));
  const auto native = controller.listing()->index(0, 0).data(DirectoryModel::NativePathRole).toByteArray();
  const int row = native == from ? 0 : 1;
  ASSERT_TRUE(controller.invokeContextAction(controller.beginContext(Source::Entry, row), Action::Cut));
  ASSERT_TRUE(controller.hasClipboardFiles());
  controller.open(dst.path());
  ASSERT_TRUE(settled(controller));
  ASSERT_EQ(controller.listing()->index(0, 0).data(DirectoryModel::NameRole).toString(), "child");
  ASSERT_TRUE(controller.invokeContextAction(controller.beginContext(Source::Background, -1), Action::Paste));
  EXPECT_FALSE(controller.hasClipboardFiles());
  ASSERT_TRUE(taskIdle(controller));
  EXPECT_EQ(::access(destination.constData(), F_OK), 0);
  EXPECT_NE(::access(from.constData(), F_OK), 0);
  EXPECT_TRUE(QFile::exists(alias));
}

TEST(ContextMenu, FolderSettingsAndRefresh) {
  using Source = DirectoryController::ContextSource;
  using Action = DirectoryController::ContextAction;
  QTemporaryDir dir(fixturePattern("context-settings"));
  ASSERT_TRUE(QDir(dir.path()).mkdir("folder"));
  writeFile(dir, ".hidden");
  DirectoryController controller;
  controller.open(dir.path());
  ASSERT_TRUE(settled(controller));
  const auto background = [&](Action action) {
    return controller.invokeContextAction(controller.beginContext(Source::Background, -1), action);
  };
  const int folder = controller.beginContext(Source::Entry, 0);
  EXPECT_FALSE(controller.contextPreview());
  EXPECT_FALSE(controller.invokeContextAction(folder, Action::QuickLook));
  const int stale = controller.beginContext(Source::Entry, 0);
  writeFile(dir, "new");
  ASSERT_TRUE(QTest::qWaitFor([&] { return controller.visibleEntryCount() == 2; }));
  EXPECT_FALSE(controller.invokeContextAction(stale, Action::Rename));
  ASSERT_TRUE(background(Action::ShowHidden));
  EXPECT_EQ(controller.visibleEntryCount(), 3);
  const bool descending = controller.listing()->sortDescending();
  ASSERT_TRUE(background(Action::ReverseSort));
  EXPECT_NE(controller.listing()->sortDescending(), descending);
  ASSERT_TRUE(background(Action::ReverseSort));
  ASSERT_TRUE(controller.listing()->index(0, 0).data(DirectoryModel::IsDirRole).toBool());
  ASSERT_TRUE(background(Action::GridView));
  EXPECT_TRUE(controller.iconView());
  ASSERT_TRUE(background(Action::ListView));
  EXPECT_FALSE(controller.iconView());
  ASSERT_TRUE(controller.invokeContextAction(controller.beginContext(Source::Entry, 0), Action::Open));
  ASSERT_TRUE(settled(controller));
  EXPECT_EQ(controller.currentPath(), dir.filePath("folder"));
}

TEST(ContextMenu, BookmarkEligibilityAndCancellation) {
  using Source = DirectoryController::ContextSource;
  using Action = DirectoryController::ContextAction;
  QTemporaryDir dir(fixturePattern("bookmark-context"));
  const ScopedXdgDataHome home(dir.path());
  ASSERT_TRUE(QDir(dir.path()).mkdir("folder"));
  writeFile(dir, "file");
  DirectoryController controller;
  controller.open(dir.path());
  auto* editor = controller.places()->bookmarks();
  ASSERT_TRUE(settled(controller));
  ASSERT_TRUE(QTest::qWaitFor([&] { return !editor->busy(); }));
  QSignalSpy requests(editor, &BookmarkEditor::editRequested);
  for (bool grid : {false, true}) {
    controller.setIconView(grid);
    const int file = controller.beginContext(Source::Entry, 1);
    EXPECT_FALSE(controller.contextBookmark());
    EXPECT_FALSE(controller.invokeContextAction(file, Action::AddBookmark));
    const int folder = controller.beginContext(Source::Entry, 0);
    ASSERT_TRUE(controller.contextBookmark());
    ASSERT_TRUE(controller.invokeContextAction(folder, Action::AddBookmark));
    EXPECT_EQ(requests.takeFirst().at(1).toString(), dir.filePath("folder"));
    editor->cancel();
    const int background = controller.beginContext(Source::Background, -1);
    ASSERT_TRUE(controller.invokeContextAction(background, Action::AddBookmark));
    EXPECT_EQ(requests.takeFirst().at(1).toString(), dir.path());
    editor->cancel();
  }
  EXPECT_FALSE(QFile::exists(dir.filePath("holonight/holonight-files/places.toml")));
}
