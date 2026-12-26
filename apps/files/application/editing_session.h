#pragma once

#include "vim_mode_controller.h"

#include <QByteArray>
#include <QString>

#include <functional>

class DirectoryController;
class NavigationSession;

class EditingSession {
 public:
  explicit EditingSession(DirectoryController& controller, NavigationSession& navigation)
      : controller_(controller), navigation_(navigation) {}
  void resetForNavigation();
  void beginSearch();
  void presentationChanged();
  void beginRename(VimModeController::InsertKind kind);
  void beginCreate(VimModeController::InsertKind kind,
                   VimModeController::CreationIntent intent = VimModeController::CreationIntent::Automatic);
  void removeActivePlaceholderIfAny();
  void updateInsertText(const QString& text);
  void commitInsertEditing();
  void cancelInsertEditing();
  void listingChanged();
  void ensureSearchCurrent();
  void updateSearchQuery(const QString& query);
  void commitSearchEditing();
  void cancelSearchEditing();

 private:
  friend struct DirectoryControllerTestAccess;
  // Bound to the owning controller for this helper's entire lifetime.
  // NOLINTNEXTLINE(cppcoreguidelines-avoid-const-or-ref-data-members)
  DirectoryController& controller_;
  // NOLINTNEXTLINE(cppcoreguidelines-avoid-const-or-ref-data-members)
  NavigationSession& navigation_;
  quint64 listing_revision_ = 0;
  quint64 search_revision_ = 0;
  QByteArray pre_search_name_;
  QByteArray edit_source_path_;
  int active_placeholder_source_row_ = -1;
  std::function<void(const VimModeController::InsertCommitResult&)> before_commit_for_test_;
};
