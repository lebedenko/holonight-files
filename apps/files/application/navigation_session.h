#pragma once
#include "directory_model.h"
#include "directory_proxy_model.h"
#include "jump_list.h"

#include <QFileSystemWatcher>
#include <QHash>

#include <HolonightFileBrowser/breadcrumb_adapter.h>
#include <holonight/navigation.h>

class DirectoryController;

class NavigationSession {
 public:
  explicit NavigationSession(DirectoryController& controller);
  [[nodiscard]] const QString& currentPath() const { return current_path_; }
  [[nodiscard]] QStringList breadcrumbLabels() const { return breadcrumbs_.labels(); }
  [[nodiscard]] QByteArray breadcrumbPath(int index) const { return breadcrumbs_.nativePathAt(index); }
  [[nodiscard]] int cursorIndex() const { return cursor_.index(); }
  [[nodiscard]] bool canGoBack() const { return jump_list_.canGoBack(); }
  [[nodiscard]] bool canGoForward() const { return jump_list_.canGoForward(); }
  [[nodiscard]] DirectoryModel& model() { return model_; }
  [[nodiscard]] const DirectoryModel& model() const { return model_; }
  [[nodiscard]] FilesDirectoryProxyModel& listing() { return proxy_; }
  [[nodiscard]] const FilesDirectoryProxyModel& listing() const { return proxy_; }
  [[nodiscard]] QModelIndex currentSourceIndex() const;
  void restoreCursor(const QModelIndex& source);
  [[nodiscard]] QString cursorPath() const;
  void watchFile(const QString& path);
  void shutdown();
  void openInternal(const QString& requestedPath, const QString& fallbackReason, const QString& restoreName,
                    bool recordHistory);
  [[nodiscard]] QString outgoingCursorName() const;
  void traverseHistory(int direction, int count);
  void cancelPendingRestore();
  void maybeApplyPendingRestore();
  void navigateInto(int proxyRow);
  void navigateParent();
  void openEntry(int proxyRow);
  void setCursorRow(qint64 row);
  void clampCursorRow();
  [[nodiscard]] QByteArray nativeNameAt(int proxyRow) const;
  [[nodiscard]] QString entryNameAt(int proxyRow) const;
  void activateBookmark(int placesRow);
  void handleBookmarkRecheckResolved(quint64 placeId, const QString& path, bool available);
  void openRestoreCandidate(const QString& path);
  void handleRestoreValidated(const QString& path, RestoreOutcome outcome);

 private:
  [[nodiscard]] QString activationPath(const QModelIndex& entry) const;

  friend struct DirectoryControllerTestAccess;
  DirectoryController& controller_;
  DirectoryModel model_;
  FilesDirectoryProxyModel proxy_;
  QFileSystemWatcher watcher_;
  QString current_path_;
  JumpList jump_list_;
  HolonightFileBrowser::BreadcrumbAdapter breadcrumbs_;
  quint64 navigation_serial_ = 0;
  quint64 restore_serial_ = 0;
  QString restore_candidate_;
  QString pending_restore_name_;
  QHash<quint64, quint64> bookmark_dispatch_navigation_serial_;
  bool awaiting_initial_load_ = false;
  Holonight::NavigationCursor cursor_;
};
