#pragma once
#include "clipboard_register.h"
#include "directory_model.h"
#include "directory_proxy_model.h"
#include "editing_session.h"
#include "file_command_router.h"
#include "jump_list.h"
#include "navigation_session.h"
#include "path_finder_model.h"
#include "places_model.h"
#include "preview_selection.h"
#include "session_lifecycle.h"
#include "sidebar_devices_model.h"
#include "sidebar_navigator.h"
#include "state/last_location_tracker.h"
#include "state/state_store.h"
#include "task_manager.h"
#include "vim_mode_controller.h"
#include "warning_sink.h"
#include "window_event_filter.h"

#include <QObject>
#include <QString>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

#include <HolonightFileBrowser/preview/preview_service.h>
#include <HolonightFileBrowser/storage/devices_model.h>
#include <holonight/input.h>
#include <memory>
#include <optional>

// QML-facing application coordinator. Private sessions own navigation, editing, preview
// selection, command parsing and lifecycle state; invokables retain the application contract.
class DirectoryController : public QObject {
  Q_OBJECT
  Q_PROPERTY(QStringList breadcrumbLabels READ breadcrumbLabels NOTIFY locationChanged)
  Q_PROPERTY(QString currentPath READ currentPath NOTIFY locationChanged)
  // Footer text: path of the row under the cursor (falls back to currentPath), with $HOME shown as ~.
  Q_PROPERTY(QString cursorPath READ cursorPath NOTIFY cursorChanged)
  Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
  Q_PROPERTY(QString directoryError READ directoryError NOTIFY directoryStateChanged)
  Q_PROPERTY(bool scanning READ scanning NOTIFY directoryStateChanged)
  Q_PROPERTY(int visibleEntryCount READ visibleEntryCount NOTIFY visibleEntryCountChanged)
  Q_PROPERTY(int cursorRow READ cursorRow NOTIFY cursorChanged)
  Q_PROPERTY(FilesDirectoryProxyModel* listing READ listing CONSTANT)
  Q_PROPERTY(PlacesModel* places READ places CONSTANT)
  Q_PROPERTY(PathFinderModel* finder READ finder CONSTANT)
  Q_PROPERTY(SidebarDevicesModel* sidebarDevices READ sidebarDevices CONSTANT)
  Q_PROPERTY(uint driveIconRevision READ driveIconRevision NOTIFY driveIconsChanged)
  Q_PROPERTY(SidebarNavigator* sidebarNavigator READ sidebarNavigator CONSTANT)
  // Sidebar rows may be activated or removed: Normal mode, no task prompt, no Quick Look
  // (device-actions REQ-F-023). One definition for Places, Devices and the sidebar's keys.
  Q_PROPERTY(bool sidebarActivationEnabled READ sidebarActivationEnabled NOTIFY interactionChanged)
  Q_PROPERTY(PreviewService* preview READ preview CONSTANT)
  Q_PROPERTY(VimModeController* vim READ vim CONSTANT)
  Q_PROPERTY(HolonightFileBrowser::SelectionSession* selection READ selection CONSTANT)
  Q_PROPERTY(bool trashView READ trashView NOTIFY locationChanged)
  Q_PROPERTY(TaskManager* tasks READ tasks CONSTANT)
  Q_PROPERTY(bool quickLookOpen READ quickLookOpen NOTIFY quickLookOpenChanged)
  Q_PROPERTY(bool historyNavigationEnabled READ historyNavigationEnabled NOTIFY interactionChanged)
  Q_PROPERTY(bool canGoBack READ canGoBack NOTIFY historyChanged)
  Q_PROPERTY(bool canGoForward READ canGoForward NOTIFY historyChanged)
  Q_PROPERTY(bool transfersEnabled READ transfersEnabled NOTIFY interactionChanged)
  Q_PROPERTY(bool iconView READ iconView NOTIFY iconViewChanged)
  Q_PROPERTY(bool canGoUp READ canGoUp NOTIFY locationChanged)
  Q_PROPERTY(int gridColumns READ gridColumns NOTIFY gridColumnsChanged)
  Q_PROPERTY(bool finderOpen READ finderOpen WRITE setFinderOpen NOTIFY finderOpenChanged)
  Q_PROPERTY(int contextCount READ contextCount NOTIFY contextChanged)
  Q_PROPERTY(bool contextBookmark READ contextBookmark NOTIFY contextChanged)
  Q_PROPERTY(bool contextPreview READ contextPreview NOTIFY contextChanged)
  Q_PROPERTY(bool hasClipboardFiles READ hasClipboardFiles NOTIFY clipboardChanged)
 public:
  enum class ContextAction : quint8 {
    Open,
    QuickLook,
    Cut,
    Copy,
    CopyPath,
    Rename,
    MoveToTrash,
    NewFile,
    NewFolder,
    Paste,
    ShowHidden,
    ReverseSort,
    ListView,
    GridView,
    AddBookmark,
  };
  Q_ENUM(ContextAction)
  enum class ContextSource : quint8 { Entry, Background, Keyboard };
  Q_ENUM(ContextSource)
  Q_INVOKABLE int beginContext(ContextSource source, int row);
  Q_INVOKABLE void cancelContext(int token);
  Q_INVOKABLE bool invokeContextAction(int token, ContextAction action);
  [[nodiscard]] int contextCount() const { return context_.count; }
  [[nodiscard]] bool contextBookmark() const;
  [[nodiscard]] bool contextPreview() const;
  [[nodiscard]] bool hasClipboardFiles() const { return !register_.paths.isEmpty(); }
  explicit DirectoryController(QObject* parent = nullptr);
  explicit DirectoryController(HolonightFileBrowser::ImageRuntimeOptions runtime, QObject* parent = nullptr);
  // A null capacity probe measures the real filesystem; tests pass a fake (device-actions REQ-C-006).
  DirectoryController(HoloNight::System::StorageController* storage, QObject* parent,
                      std::shared_ptr<const CapacityProbe> capacity = {});
  DirectoryController(HoloNight::System::StorageController* storage, QObject* parent,
                      std::shared_ptr<const CapacityProbe> capacity, HolonightFileBrowser::ImageRuntimeOptions runtime);
  [[nodiscard]] QString currentPath() const { return navigation_.currentPath(); }
  [[nodiscard]] QString cursorPath() const;
  [[nodiscard]] QString statusMessage() const { return status_message_; }
  [[nodiscard]] QString directoryError() const { return navigation_.model().directoryError(); }
  [[nodiscard]] bool scanning() const { return navigation_.model().scanning(); }
  [[nodiscard]] int visibleEntryCount() const { return navigation_.listing().rowCount(); }
  [[nodiscard]] int cursorRow() const { return qMax(0, navigation_.cursorIndex()); }
  FilesDirectoryProxyModel* listing() { return &navigation_.listing(); }
  PlacesModel* places() { return &places_; }
  PathFinderModel* finder() { return &finder_; }
  SidebarDevicesModel* sidebarDevices() { return &sidebar_devices_; }
  DevicesModel* devices() { return devices_; }
  [[nodiscard]] uint driveIconRevision() const { return drive_icon_revision_; }
  Q_INVOKABLE QString driveIconName(const QString& driveId) const;
  SidebarNavigator* sidebarNavigator() { return &navigator_; }
  [[nodiscard]] bool sidebarActivationEnabled() const;
  PreviewService* preview() { return &preview_; }
  VimModeController* vim() { return &vim_; }
  TaskManager* tasks() { return &tasks_; }
  [[nodiscard]] bool quickLookOpen() const { return preview_selection_.quickLookOpen(); }
  [[nodiscard]] bool finderOpen() const { return finder_open_; }
  void setFinderOpen(bool open);
  [[nodiscard]] bool historyNavigationEnabled() const;
  [[nodiscard]] bool canGoBack() const { return trash_view_ || navigation_.canGoBack(); }
  [[nodiscard]] bool canGoForward() const { return !trash_view_ && navigation_.canGoForward(); }
  [[nodiscard]] QStringList breadcrumbLabels() const { return navigation_.breadcrumbLabels(); }
  [[nodiscard]] bool iconView() const { return icon_view_; }
  [[nodiscard]] bool canGoUp() const;
  [[nodiscard]] int gridColumns() const { return grid_columns_; }
  Q_INVOKABLE void setIconView(bool icons);
  Q_INVOKABLE void setGridDimensions(int columns, int rows);
  Q_INVOKABLE void selectEntry(int row, int modifiers = 0);
  HolonightFileBrowser::SelectionSession* selection() { return vim_.selection(); }
  void syncSelection();
  Q_INVOKABLE void activateEntry(int row);
  Q_INVOKABLE void goUp();
  Q_INVOKABLE void activateBreadcrumb(int index);
  Q_INVOKABLE void open(const QString& path, const QString& fallbackReason = {});
  Q_INVOKABLE bool acceptFinderResult(int row);
  // Number of listing rows that fit in the viewport; Ctrl+U / Ctrl+D move half of it.
  Q_INVOKABLE void setViewportRows(int rows) { viewport_rows_ = qMax(1, rows); }
  // Copies the absolute path of the entry under the cursor (the current directory for ".." or an empty listing).
  Q_INVOKABLE void copyCursorPath();
  // Bookmark activation entry point (SPEC.md REQ-F-022): PlaceRow calls this instead of open()
  // for origin === Bookmark rows. Home/XDG rows keep calling open(path) directly (unchanged --
  // both are guaranteed available whenever shown, REQ-C-005/REQ-C-006).
  Q_INVOKABLE void activateBookmark(int placesRow);
  Q_INVOKABLE void navigateInto(int proxyRow);
  Q_INVOKABLE void navigateParent();
  Q_INVOKABLE void openEntry(int proxyRow);
  [[nodiscard]] bool trashView() const { return trash_view_; }
  // Header buttons: always one step, discarding any pending vim count (REQ-F-033).
  Q_INVOKABLE void goBack();
  Q_INVOKABLE void goForward();
  // Ctrl+O / Ctrl+I: consume the pending vim count as the step count (REQ-F-007/011/023).
  Q_INVOKABLE void navigateHistoryBack();
  Q_INVOKABLE void navigateHistoryForward();
  Q_INVOKABLE void toggleHidden();
  Q_INVOKABLE void toggleSortDirection();
  Q_INVOKABLE void resetNavigationInput() { commands_.reset(); }
  // Returns true when key was recognized and consumed. key is either the raw event.text (e.g.
  // "j", "5", "G") or a synthetic name QML supplies for non-printable keys ("Return"). Returns
  // false while INSERT/SEARCH hold keyboard focus on their own text field (REQ-C-001) — QML never
  // routes those fields' key events through here in the first place, but handleKey() still needs
  // to be a safe no-op if it were called (e.g. from a stale connection).
  Q_INVOKABLE bool handleKey(const QString& key);
  // INSERT — bound to the inline editor's text field (DirectoryListing.qml).
  Q_INVOKABLE void updateInsertText(const QString& text);
  Q_INVOKABLE void commitInsertEditing();
  Q_INVOKABLE void cancelInsertEditing();
  // SEARCH — bound to the status bar's search field (ModeStatusBar.qml).
  Q_INVOKABLE void updateSearchQuery(const QString& query);
  Q_INVOKABLE void commitSearchEditing();
  Q_INVOKABLE void cancelSearchEditing();
  [[nodiscard]] bool transfersEnabled() const;
  Q_INVOKABLE [[nodiscard]] QString dragUriList(int row) const;
  Q_INVOKABLE [[nodiscard]] QString dropDestination(int row) const;
  Q_INVOKABLE bool submitDrop(const QList<QUrl>& urls, int row, int action);
  Q_INVOKABLE void shutdown();
  // C++-only startup wiring from main() (SPEC.md REQ-C-006). While enabled, shutdown() saves the
  // session's last Local folder to state.toml (REQ-F-017/018).
  void configureRestore(bool enabled) { lifecycle_.configureRestore(enabled); }
  // Validates path on the worker thread, then opens it, or home with the matching fallback reason
  // (REQ-F-012/013). Discarded if any other navigation happens first.
  void openRestoreCandidate(const QString& path);

 signals:
  void contextChanged();
  void clipboardChanged();
  void driveIconsChanged();
  void iconViewChanged();
  void locationChanged();
  void historyChanged();
  void cursorChanged();
  void directoryStateChanged();
  void visibleEntryCountChanged();
  void statusMessageChanged();
  void interactionChanged();
  void quickLookOpenChanged();
  void finderOpenChanged();
  void gridColumnsChanged();
  void navigated();
  void commandPaletteRequested();
  void finderRequested(bool directoriesOnly);
  void shutdownFinished();

 private:
  friend class NavigationSession;
  friend struct DirectoryControllerTestAccess;

  [[nodiscard]] static bool matchesNativePath(const QModelIndex& entry, const QString& path);
  void setStatusMessage(const QString& message);
  void setTrashView(bool active);
  void updateHistory();
  void updateInteraction();
  void updateDirectoryState();
  void updateCursor(bool listingChanged = false);
  void invalidatePath(const QString& path);
  void resetForNavigation();
  // restoreName is the entry the cursor lands on once the new listing settles; empty means row 0.
  // recordHistory is false only for history traversal, which has already moved the jump list.
  void openInternal(const QString& requestedPath, const QString& fallbackReason, const QString& restoreName,
                    bool recordHistory);
  void traverseHistory(int direction, int count);
  void maybeApplyPendingRestore();
  void cancelPendingRestore();
  void listingChanged();
  void ensureSearchCurrent();

  int takeCount();
  void setCursorRow(qint64 row);
  void syncPreviewTarget();
  [[nodiscard]] bool canPreviewSelection() const;

  void handleRestoreValidated(const QString& path, RestoreOutcome outcome);
  void handleBookmarkRecheckResolved(quint64 placeId, const QString& path, bool available);
  [[nodiscard]] QString entryNameAt(int proxyRow) const;
  void beginRename(VimModeController::InsertKind kind);
  void beginCreate(VimModeController::InsertKind kind);
  [[nodiscard]] QStringList collectVisualSelectionPaths() const;
  void yankOrCut(bool cut, bool wholeVisualSelection);
  void pasteRegister();
  void requestTrash(bool wholeVisualSelection);

  PlacesModel places_;
  PathFinderModel finder_;
  struct FinderSelection {
    QByteArray native;
    QString query;
    bool directory;
  };
  std::optional<FinderSelection> pending_finder_selection_;
  HoloNight::System::StorageController* storage_;
  uint drive_icon_revision_ = 0;
  DevicesModel* devices_;
  SidebarDevicesModel sidebar_devices_{*devices_, *storage_};
  SidebarNavigator navigator_{&places_, &sidebar_devices_};  // After both models it walks.
  PreviewService preview_;
  VimModeController vim_;
  TaskManager tasks_;
  bool trash_view_ = false;
  struct Context {
    int token = 0;
    int count = -1;
    QString directory;
    QByteArray target;
    QList<QByteArray> selection;
  } context_;
  int next_context_ = 0;
  void invalidateContext();
  ClipboardRegister register_;

  // Last published values for derived properties with multiple independent inputs.
  bool back_available_ = false;
  bool forward_available_ = false;
  bool sidebar_enabled_ = true;
  bool history_enabled_ = true;
  bool transfers_enabled_ = true;
  bool scanning_ = false;
  QString directory_error_;
  int cursor_row_ = 0;
  QString cursor_path_;
  bool finder_open_ = false;
  QString status_message_;
  int viewport_rows_ = 20;
  int grid_columns_ = 1;
  bool icon_view_ = false;

  NavigationSession navigation_{*this};
  EditingSession editing_{*this, navigation_};
  PreviewSelection preview_selection_{*this, navigation_};
  SessionLifecycle lifecycle_{*this, navigation_};
  Holonight::InputPreferences input_preferences_;
  FileCommandRouter commands_;
  WindowEventFilter window_events_{*this};
  void execute(const FileCommand& command);
};
