#pragma once

#include "state/last_location_tracker.h"
#include "state/state_store.h"
#include "warning_sink.h"

#include <QSet>

#include <memory>

class DirectoryController;
class NavigationSession;

class SessionLifecycle {
 public:
  explicit SessionLifecycle(DirectoryController& controller, NavigationSession& navigation);
  void configureRestore(bool enabled) { restore_enabled_ = enabled; }
  [[nodiscard]] bool started() const { return started_; }
  void recordLoad(const QString& path, LocationClassifier::Classification classification) {
    last_location_tracker_.recordLoad(path, classification);
  }
  void saveState();
  void shutdown();
  void workerFinished(const QObject* worker);

 private:
  friend struct DirectoryControllerTestAccess;
  // Bound to the owning controller for this helper's entire lifetime.
  // NOLINTNEXTLINE(cppcoreguidelines-avoid-const-or-ref-data-members)
  DirectoryController& controller_;
  // NOLINTNEXTLINE(cppcoreguidelines-avoid-const-or-ref-data-members)
  NavigationSession& navigation_;
  LastLocationTracker last_location_tracker_;
  StateStore state_store_;
  std::shared_ptr<WarningSink> warnings_ = std::make_shared<StderrWarningSink>();
  bool restore_enabled_ = false;
  bool state_saved_ = false;
  QSet<const QObject*> pending_workers_;
  bool started_ = false;
  bool finished_ = false;
};
