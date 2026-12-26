#include "editing_session.h"

#include "directory_controller.h"

#include <QFile>

#include <array>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>

void EditingSession::resetForNavigation() {
  edit_source_path_.clear();
  controller_.vim()->cancelInsert();
  removeActivePlaceholderIfAny();
  navigation_.listing().setEditing(false);
  controller_.vim()->exitVisual();
  controller_.vim()->resetSearch();
  pre_search_name_.clear();
  ++listing_revision_;
}
void EditingSession::beginSearch() {
  navigation_.cancelPendingRestore();
  pre_search_name_ = navigation_.nativeNameAt(controller_.cursorRow());
  controller_.vim()->enterSearch(controller_.cursorRow());
}
void EditingSession::presentationChanged() {
  ++listing_revision_;
  controller_.vim()->updateSearchPositions(navigation_.entryNameAt(controller_.cursorRow()));
}
void EditingSession::beginRename(VimModeController::InsertKind kind) {
  // Entering a mode commits to the current cursor; suspendUpdates() below would otherwise settle
  // the partial listing and apply the restore under the editor.
  navigation_.cancelPendingRestore();
  edit_source_path_ = navigation_.currentSourceIndex().data(DirectoryModel::NativePathRole).toByteArray();
  if (edit_source_path_.isEmpty()) {
    return;  // nothing selected to rename; the key is still consumed by the caller
  }
  navigation_.listing().setEditing(true);
  navigation_.model().suspendUpdates();
  controller_.vim()->enterInsert(kind, navigation_.cursorIndex(), navigation_.currentPath(),
                                 navigation_.entryNameAt(navigation_.cursorIndex()));
}
void EditingSession::beginCreate(VimModeController::InsertKind kind, VimModeController::CreationIntent intent) {
  navigation_.cancelPendingRestore();
  navigation_.listing().setEditing(true);
  navigation_.model().suspendUpdates();
  const bool below = kind == VimModeController::InsertKind::CreateBelow;
  QString anchorName;
  bool anchorIsDir = false;
  if (navigation_.listing().rowCount() > 0) {
    const int anchorProxyRow = qBound(0, navigation_.cursorIndex(), navigation_.listing().rowCount() - 1);
    const auto anchorSourceIndex = navigation_.listing().mapToSource(navigation_.listing().index(anchorProxyRow, 0));
    anchorName = navigation_.model().data(anchorSourceIndex, DirectoryModel::NameRole).toString();
    anchorIsDir = navigation_.model().data(anchorSourceIndex, DirectoryModel::IsDirRole).toBool();
  }
  const int placeholderSourceRow = navigation_.model().rowCount();
  navigation_.listing().setPlaceholder(placeholderSourceRow, anchorName, anchorIsDir, below);
  navigation_.model().insertPlaceholderRow();
  active_placeholder_source_row_ = placeholderSourceRow;
  const int visualRow = navigation_.listing().mapFromSource(navigation_.model().index(placeholderSourceRow)).row();
  navigation_.setCursorRow(visualRow);
  controller_.vim()->enterInsert(kind, visualRow, navigation_.currentPath(), {}, intent);
}
void EditingSession::removeActivePlaceholderIfAny() {
  if (active_placeholder_source_row_ < 0) {
    return;
  }
  navigation_.model().removePlaceholderRow(active_placeholder_source_row_);
  navigation_.listing().setPlaceholder(-1, {}, false, false);
  active_placeholder_source_row_ = -1;
}
void EditingSession::updateInsertText(const QString& text) { controller_.vim()->setInsertText(text); }
void EditingSession::commitInsertEditing() {
  const auto commit = controller_.vim()->commitInsert();
  if (commit.action == VimModeController::InsertCommitAction::None) {
    return;  // REQ-F-037/038: validation failed; stays in INSERT for correction
  }

  if (before_commit_for_test_) {
    before_commit_for_test_(commit);
  }
  bool succeeded = false;
  int operationError = 0;
  QString detail;
  switch (commit.action) {
    case VimModeController::InsertCommitAction::Touch: {
      const std::array<timespec, 2> times{{{.tv_sec = 0, .tv_nsec = UTIME_OMIT}, {.tv_sec = 0, .tv_nsec = UTIME_NOW}}};
      succeeded = ::utimensat(AT_FDCWD, edit_source_path_.constData(), times.data(), AT_SYMLINK_NOFOLLOW) == 0;
      operationError = succeeded ? 0 : errno;
      break;
    }
    case VimModeController::InsertCommitAction::Rename: {
      succeeded = ::renameat2(AT_FDCWD, edit_source_path_.constData(), AT_FDCWD,
                              QFile::encodeName(commit.new_path).constData(), RENAME_NOREPLACE) == 0;
      operationError = succeeded ? 0 : errno;
      break;
    }
    case VimModeController::InsertCommitAction::CreateDirectory:
      succeeded = ::mkdir(QFile::encodeName(commit.new_path).constData(), 0777) == 0;
      operationError = succeeded ? 0 : errno;
      break;
    case VimModeController::InsertCommitAction::CreateFile: {
      QFile file(commit.new_path);
      succeeded = file.open(QIODevice::WriteOnly | QIODevice::NewOnly);
      operationError = succeeded ? 0 : errno;
      detail = file.errorString();
      break;
    }
    case VimModeController::InsertCommitAction::None:
      break;
  }

  if (!succeeded) {
    QString message;
    if (operationError == EEXIST) {
      message = DirectoryController::tr("An entry with that name already exists");
    } else if (operationError == EACCES || operationError == EPERM) {
      message = DirectoryController::tr("Permission denied");
    } else if (operationError == ENOENT) {
      message = DirectoryController::tr("Entry or parent folder no longer exists");
    } else {
      message = DirectoryController::tr("Operation failed: %1")
                    .arg(detail.isEmpty() ? QString::fromLocal8Bit(std::strerror(operationError)) : detail);
    }
    controller_.vim()->reportCommitFailed(message);
    return;
  }

  controller_.finder()->invalidatePaths({navigation_.currentPath()});
  const bool wasCreate = controller_.vim()->editingIsCreate();
  edit_source_path_.clear();
  controller_.vim()->reportCommitSucceeded();
  if (wasCreate) {
    // The now-real entry reappears via the immediate refresh below; remove the stand-in first so
    // it isn't briefly duplicated.
    removeActivePlaceholderIfAny();
  }
  navigation_.listing().setEditing(false);
  navigation_.model().resumeUpdates();
}
void EditingSession::cancelInsertEditing() {
  edit_source_path_.clear();
  controller_.vim()->cancelInsert();
  removeActivePlaceholderIfAny();
  navigation_.listing().setEditing(false);
  navigation_.model().resumeUpdates();
}
void EditingSession::listingChanged() {
  ++listing_revision_;
  navigation_.clampCursorRow();
  if (controller_.vim()->currentMode() == VimModeController::Mode::Search) {
    ensureSearchCurrent();
    controller_.vim()->updateSearchPositions(navigation_.entryNameAt(navigation_.cursorIndex()));
  }
}
void EditingSession::ensureSearchCurrent() {
  if (search_revision_ == listing_revision_) {
    return;
  }
  QStringList names;
  for (int row = 0; row < navigation_.listing().rowCount(); ++row) {
    names.append(navigation_.entryNameAt(row));
  }
  search_revision_ = listing_revision_;
  controller_.vim()->refreshSearch(names);
}
void EditingSession::updateSearchQuery(const QString& query) {
  if (controller_.vim()->currentMode() != VimModeController::Mode::Search) {
    return;
  }
  QStringList names;
  for (int row = 0; row < navigation_.listing().rowCount(); ++row) {
    names.append(navigation_.entryNameAt(row));
  }
  controller_.vim()->setSearchQuery(query, names);
  search_revision_ = listing_revision_;
  const int best = controller_.vim()->searchBestRow();
  if (best >= 0) {
    navigation_.setCursorRow(best);
  }
  controller_.vim()->updateSearchPositions(navigation_.entryNameAt(navigation_.cursorIndex()));
}
void EditingSession::commitSearchEditing() { controller_.vim()->commitSearch(); }
void EditingSession::cancelSearchEditing() {
  int restoreRow = controller_.vim()->cancelSearch();
  for (int row = 0; row < navigation_.listing().rowCount(); ++row) {
    if (navigation_.nativeNameAt(row) == pre_search_name_) {
      restoreRow = row;
      break;
    }
  }
  ++listing_revision_;  // The cached rows belonged to the cancelled query.
  navigation_.setCursorRow(restoreRow);
}
