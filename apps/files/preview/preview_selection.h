#pragma once

#include <QByteArray>

class DirectoryController;
class NavigationSession;

class PreviewSelection {
 public:
  explicit PreviewSelection(DirectoryController& controller, NavigationSession& navigation)
      : controller_(controller), navigation_(navigation) {}
  [[nodiscard]] bool quickLookOpen() const { return quick_look_open_; }
  void setQuickLookOpen(bool open);
  void invalidate();
  void syncPreviewTarget();
  [[nodiscard]] bool canPreviewSelection() const;

 private:
  // Bound to the owning controller for this helper's entire lifetime.
  // NOLINTNEXTLINE(cppcoreguidelines-avoid-const-or-ref-data-members)
  DirectoryController& controller_;
  // NOLINTNEXTLINE(cppcoreguidelines-avoid-const-or-ref-data-members)
  NavigationSession& navigation_;
  QByteArray preview_target_path_;
  quint64 preview_revision_ = 0;
  bool quick_look_open_ = false;
};
