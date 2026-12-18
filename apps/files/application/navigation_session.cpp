#include "navigation_session.h"

#include "directory_controller.h"
#include "native_operation_path.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QUrl>

NavigationSession::NavigationSession(DirectoryController& controller) : controller_(controller) {
  proxy_.setSourceModel(&model_);
  model_.setPlaceIcons(controller_.places()->placeIcons());
  const auto refresh = [this](const QString& path) {
    controller_.invalidatePath(path);
    model_.refresh();
  };
  QObject::connect(&watcher_, &QFileSystemWatcher::directoryChanged, &controller_, refresh);
  QObject::connect(&watcher_, &QFileSystemWatcher::fileChanged, &controller_, refresh);
}
QModelIndex NavigationSession::currentSourceIndex() const {
  return proxy_.mapToSource(proxy_.index(cursor_.index(), 0));
}
void NavigationSession::restoreCursor(const QModelIndex& source) {
  const auto target = proxy_.mapFromSource(source);
  cursor_.setIndex(target.isValid() ? target.row() : 0);
}
QString NavigationSession::cursorPath() const {
  const auto path = currentSourceIndex().data(DirectoryModel::PathRole).toString();
  return model_.directoryError().isEmpty() && !path.isEmpty() ? path : current_path_;
}
void NavigationSession::watchFile(const QString& path) {
  const auto watched = watcher_.files();
  if (watched.contains(path)) {
    return;
  }
  if (!watched.isEmpty()) {
    watcher_.removePaths(watched);
  }
  if (!path.isEmpty()) {
    watcher_.addPath(path);
  }
}
void NavigationSession::shutdown() {
  restore_candidate_.clear();
  model_.shutdown();
}
void NavigationSession::openInternal(const QString& requestedPath, const QString& fallbackReason,
                                     const QString& restoreName, bool recordHistory) {
  // Cleaned but not symlink-resolved, so history entries dedup by what the breadcrumb shows
  // (REQ-C-003).
  const auto path =
      requestedPath.isEmpty() ? requestedPath : QDir::cleanPath(QFileInfo(requestedPath).absoluteFilePath());
  if (recordHistory) {
    jump_list_.recordVisit(path, outgoingCursorName());
  }
  const auto watched = watcher_.directories() + watcher_.files();
  if (!watched.isEmpty()) {
    watcher_.removePaths(watched);
  }
  ++navigation_serial_;
  controller_.resetForNavigation();
  const bool moved = current_path_ != path;
  current_path_ = path;
  breadcrumbs_.setPath(QFile::encodeName(path));
  controller_.devices()->navigationChanged(path);
  controller_.setStatusMessage(fallbackReason);
  cursor_.clear();
  // Every navigation replaces whatever restore a superseded one was still waiting on (REQ-F-016).
  awaiting_initial_load_ = false;
  pending_restore_name_ = restoreName;
  model_.load(path);
  // Armed only after load() returns: its synchronous reset emits model changes against an empty
  // listing, which must not count as the load settling.
  awaiting_initial_load_ = true;
  watcher_.addPath(path);
  controller_.updateHistory();
  if (moved) {
    emit controller_.locationChanged();
  }
  emit controller_.navigated();
}
QString NavigationSession::outgoingCursorName() const {
  // A listing that never settled has no trustworthy row to come back to (REQ-F-039).
  if (awaiting_initial_load_ || cursor_.index() < 0 || cursor_.index() >= proxy_.rowCount()) {
    return {};
  }
  // History stores QStrings. Preserve undecodable bytes with the same escapes as file operations.
  return operationPath(nativeNameAt(cursor_.index()));
}
void NavigationSession::traverseHistory(int direction, int count) {
  // Rechecked here, not only in QML bindings, so direct callers get the same gating
  // (REQ-F-021/022). Quick Look pins the file even when history bypasses the command router.
  // The count was already consumed by the caller (REQ-F-023).
  if (!controller_.historyNavigationEnabled()) {
    return;
  }
  const auto result = jump_list_.traverse(direction, count, outgoingCursorName(),
                                          [](const QString& path) { return QFileInfo(path).isDir(); });
  const auto skipped =
      result.skipped_paths.isEmpty()
          ? QString{}
          : DirectoryController::tr("Skipped missing: %1").arg(result.skipped_paths.join(QStringLiteral(", ")));
  if (result.moved) {
    openInternal(result.target_path, skipped, result.restore_name, /*recordHistory=*/false);
  } else if (!skipped.isEmpty()) {
    controller_.updateHistory();
    controller_.setStatusMessage(skipped);
  }
}
void NavigationSession::cancelPendingRestore() {
  awaiting_initial_load_ = false;
  pending_restore_name_.clear();
}
void NavigationSession::maybeApplyPendingRestore() {
  // Watcher refreshes also settle through model changes, but by then the flag is already cleared
  // (REQ-F-017).
  if (!awaiting_initial_load_ || model_.scanning()) {
    return;
  }
  const auto name = operationBytes(pending_restore_name_);
  cancelPendingRestore();
  int row = 0;
  if (!name.isEmpty()) {
    for (int candidate = 0; candidate < proxy_.rowCount(); ++candidate) {
      if (nativeNameAt(candidate) == name) {  // case-sensitive (REQ-C-004)
        row = candidate;
        break;
      }
    }
  }
  setCursorRow(row);
}
QString NavigationSession::activationPath(const QModelIndex& entry) const {
  auto path = entry.data(DirectoryModel::PathRole).toString();
  if (!path.isEmpty() && QFile::encodeName(path) != entry.data(DirectoryModel::NativePathRole).toByteArray()) {
    controller_.setStatusMessage(
        DirectoryController::tr("Cannot open this entry because its name cannot be represented exactly."));
    return {};
  }
  return path;
}
void NavigationSession::navigateInto(int proxyRow) {
  const auto path = activationPath(proxy_.index(proxyRow, 0));
  if (!path.isEmpty()) {
    controller_.open(path);
  }
}
void NavigationSession::navigateParent() {
  if (current_path_.isEmpty() || QDir(current_path_).isRoot()) {
    return;
  }
  const QFileInfo exited(current_path_);
  // Land on the directory just left (REQ-F-018); row 0 when it is no longer listed (REQ-F-019).
  openInternal(exited.absolutePath(), {}, exited.fileName(), /*recordHistory=*/true);
}
void NavigationSession::openEntry(int proxyRow) {
  const auto entry = proxy_.index(proxyRow, 0);
  const auto path = activationPath(entry);
  if (path.isEmpty()) {
    return;
  }
  if (entry.data(DirectoryModel::IsDirRole).toBool()) {
    controller_.open(path);
  } else {
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
  }
}
void NavigationSession::setCursorRow(qint64 row) {
  // Any cursor placement other than the restore's own supersedes a pending restore (REQ-F-015);
  // maybeApplyPendingRestore() clears the pending state before calling here.
  cancelPendingRestore();
  const int last = proxy_.rowCount() - 1;
  const bool visual = controller_.vim()->currentMode() == VimModeController::Mode::Visual;
  if (visual && last < 0) {
    controller_.vim()->exitVisual();
  }
  cursor_.setIndex(row);
  controller_.vim()->selection()->move(cursor_.index());
  controller_.vim()->updateSearchPositions(entryNameAt(cursor_.index()));
  controller_.updateCursor();
}
void NavigationSession::clampCursorRow() {
  const int last = proxy_.rowCount() - 1;
  const bool visual = controller_.vim()->currentMode() == VimModeController::Mode::Visual;
  if (visual && last < 0) {
    controller_.vim()->exitVisual();
  }
  QVector<QByteArray> ids;
  ids.reserve(proxy_.rowCount());
  for (int row = 0; row < proxy_.rowCount(); ++row) {
    ids.append(proxy_.index(row, 0).data(DirectoryModel::NativePathRole).toByteArray());
  }
  cursor_.reconcile(std::move(ids));
  controller_.vim()->selection()->restoreCursor(
      proxy_.index(cursor_.index(), 0).data(DirectoryModel::NativePathRole).toByteArray());
}
QByteArray NavigationSession::nativeNameAt(int proxyRow) const {
  const auto path = proxy_.index(proxyRow, 0).data(DirectoryModel::NativePathRole).toByteArray();
  return path.mid(path.lastIndexOf('/') + 1);
}
QString NavigationSession::entryNameAt(int proxyRow) const {
  if (proxyRow < 0 || proxyRow >= proxy_.rowCount()) {
    return {};
  }
  return model_.data(proxy_.mapToSource(proxy_.index(proxyRow, 0)), DirectoryModel::NameRole).toString();
}
void NavigationSession::activateBookmark(int placesRow) {
  if (!controller_.sidebarActivationEnabled()) {
    return;
  }
  if (const auto placeId = controller_.places()->recheckBookmark(placesRow); placeId != 0) {
    bookmark_dispatch_navigation_serial_[placeId] = navigation_serial_;
  }
}
void NavigationSession::handleBookmarkRecheckResolved(quint64 placeId, const QString& path, bool available) {
  const auto dispatchSerial = bookmark_dispatch_navigation_serial_.take(placeId);
  if (dispatchSerial != navigation_serial_ || !controller_.sidebarActivationEnabled()) {
    return;  // Navigation or an interaction guard intervened while the check was pending.
  }
  if (available) {
    controller_.open(path);
  } else {
    controller_.setStatusMessage(DirectoryController::tr("Location is currently unavailable"));
  }
}
void NavigationSession::openRestoreCandidate(const QString& path) {
  restore_candidate_ = path;
  restore_serial_ = navigation_serial_;
  model_.validateForRestore(path);
}
void NavigationSession::handleRestoreValidated(const QString& path, RestoreOutcome outcome) {
  if (path != restore_candidate_ || restore_serial_ != navigation_serial_) {
    return;
  }
  restore_candidate_.clear();
  if (outcome == RestoreOutcome::Ok) {
    controller_.open(path);
  } else {
    controller_.open(QStandardPaths::writableLocation(QStandardPaths::HomeLocation), restoreOutcomeReason(outcome));
  }
}
