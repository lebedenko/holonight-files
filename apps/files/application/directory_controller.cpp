#include "directory_controller.h"

#include "drive_icon.h"
#include "file_transfer.h"
#include "native_operation_path.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QPersistentModelIndex>

#include <HolonightFileBrowser/grid_navigation.h>
#include <HolonightFileBrowser/native_path.h>
#include <sys/stat.h>
#include <utility>

namespace {
Holonight::NavigationCommand navigationMotion(const FileCommand& command) {
  using Kind = FileCommand::Kind;
  using N = Holonight::NavigationCommand;
  switch (command.kind) {
    case Kind::Move:
      return command.count < 0 ? N::Previous : N::Next;
    case Kind::MoveHorizontal:
      return command.count < 0 ? N::Left : N::Right;
    case Kind::First:
      return N::First;
    case Kind::Last:
      return N::Last;
    case Kind::Page:
      return command.count < 0 ? N::PageUp : N::PageDown;
    default:
      return command.count < 0 ? N::HalfPageUp : N::HalfPageDown;
  }
}
}  // namespace

QString DirectoryController::driveIconName(const QString& driveId) const {
  return resolveDriveIcon(storage_->drives()->find(driveId));
}

DirectoryController::DirectoryController(QObject* parent) : DirectoryController(nullptr, parent) {}
DirectoryController::DirectoryController(HolonightFileBrowser::ImageRuntimeOptions runtime, QObject* parent)
    : DirectoryController(nullptr, parent, {}, std::move(runtime)) {}
DirectoryController::DirectoryController(HoloNight::System::StorageController* storage, QObject* parent,
                                         std::shared_ptr<const CapacityProbe> capacity)
    : DirectoryController(storage, parent, std::move(capacity), HolonightFileBrowser::defaultImageRuntimeOptions()) {}
DirectoryController::DirectoryController(HoloNight::System::StorageController* storage, QObject* parent,
                                         std::shared_ptr<const CapacityProbe> capacity,
                                         HolonightFileBrowser::ImageRuntimeOptions runtime)
    : QObject(parent),
      storage_(storage != nullptr ? storage : new HoloNight::System::StorageController(this)),
      devices_(new DevicesModel(storage_, this, std::move(capacity))),
      preview_({.directory = std::move(runtime.directory), .enableAvifAndHeif = true}) {
  if (storage == nullptr) {
    storage_->setParent(devices_);
  }
  connect(this, &DirectoryController::locationChanged, this, &DirectoryController::invalidateContext);
  connect(this, &DirectoryController::iconViewChanged, this, &DirectoryController::invalidateContext);
  connect(this, &DirectoryController::cursorChanged, this, &DirectoryController::invalidateContext);
  connect(this, &DirectoryController::interactionChanged, this, &DirectoryController::invalidateContext);
  connect(&vim_, &VimModeController::changed, this, &DirectoryController::invalidateContext);
  connect(&navigation_.model(), &DirectoryModel::changed, this, &DirectoryController::invalidateContext);
  connect(&preview_, &PreviewService::changed, this, [this] {
    if (context_.count == 1) {
      emit contextChanged();
    }
  });
  auto* drives = storage_->drives();
  const auto refreshIcons = [this] {
    ++drive_icon_revision_;
    emit driveIconsChanged();
  };
  connect(drives, &QAbstractItemModel::dataChanged, this, refreshIcons);
  connect(drives, &QAbstractItemModel::modelReset, this, refreshIcons);
  connect(drives, &QAbstractItemModel::rowsInserted, this, refreshIcons);
  connect(drives, &QAbstractItemModel::rowsRemoved, this, refreshIcons);
  connect(&input_preferences_, &Holonight::InputPreferences::profileChanged, this,
          &DirectoryController::resetNavigationInput);
  connect(devices_, &DevicesModel::openRequested, this, [this](const QString& path) { open(path); });
  connect(devices_, &DevicesModel::operationFailed, this, &DirectoryController::setStatusMessage);
  connect(devices_, &DevicesModel::recoveryRequested, this,
          [this] { open(QDir::homePath(), tr("Storage was unmounted or disconnected. Returned to Home.")); });
  QCoreApplication::instance()->installEventFilter(&window_events_);
  // Ahead of the forwarding connection, so observers never see a settled listing whose cursor has
  // not yet been restored.
  connect(&navigation_.model(), &DirectoryModel::changed, this, &DirectoryController::maybeApplyPendingRestore);
  connect(&navigation_.model(), &DirectoryModel::changed, this, &DirectoryController::syncSelection);
  connect(&navigation_.model(), &DirectoryModel::changed, this, &DirectoryController::updateDirectoryState);
  connect(&navigation_.model(), &DirectoryModel::shutdownFinished, this,
          [this] { lifecycle_.workerFinished(&navigation_.model()); });
  connect(&navigation_.model(), &DirectoryModel::locationResolved, devices_, &DevicesModel::resolvedLocation);
  connect(&navigation_.model(), &DirectoryModel::restoreValidated, this, &DirectoryController::handleRestoreValidated);
  connect(places_.bookmarks(), &BookmarkEditor::notice, this, &DirectoryController::setStatusMessage);
  connect(&places_, &PlacesModel::bookmarkRecheckResolved, this, &DirectoryController::handleBookmarkRecheckResolved);
  connect(&navigation_.model(), &DirectoryModel::loadSucceeded, this,
          [this](const QString& path, LocationClassifier::Classification classification) {
            lifecycle_.recordLoad(path, classification);
          });
  connect(&finder_, &PathFinderModel::shutdownFinished, this, [this] { lifecycle_.workerFinished(&finder_); });
  connect(&preview_, &PreviewService::shutdownFinished, this, [this] { lifecycle_.workerFinished(&preview_); });
  connect(this, &DirectoryController::quickLookOpenChanged, this, &DirectoryController::updateInteraction);
  connect(&vim_, &VimModeController::changed, this, &DirectoryController::updateInteraction);
  connect(&tasks_, &TaskManager::changed, this, [this] {
    if (tasks_.hasPrompt()) {
      commands_.reset();
      preview_selection_.setQuickLookOpen(false);
    }
    updateInteraction();
  });
  connect(&tasks_, &TaskManager::shutdownFinished, this, [this] { lifecycle_.workerFinished(&tasks_); });
  connect(&tasks_, &TaskManager::taskFinished, this, [this](const QStringList& affectedDirs) {
    // Renders through the same normalStatusLabel/statusMessage channel open()'s fallbackReason
    // already uses (REQ-F-034/035) — no new ModeStatusBar branch needed for the summary itself.
    finder_.invalidatePaths(affectedDirs);
    setStatusMessage(tasks_.lastSummaryText());
    devices_->refreshCapacity();  // A copy or delete just changed free space somewhere.
    // In addition to (not instead of) the existing QFileSystemWatcher-driven refresh, so the
    // listing updates deterministically right after a paste/trash rather than only whenever the
    // watcher happens to coalesce a filesystem event.
    if (affectedDirs.contains(navigation_.currentPath())) {
      navigation_.model().refresh();
    }
  });
  connect(&navigation_.listing(), &QAbstractItemModel::rowsInserted, this,
          &DirectoryController::visibleEntryCountChanged);
  connect(&navigation_.listing(), &QAbstractItemModel::rowsRemoved, this,
          &DirectoryController::visibleEntryCountChanged);
  connect(&navigation_.listing(), &QAbstractItemModel::modelReset, this,
          &DirectoryController::visibleEntryCountChanged);
  connect(&navigation_.listing(), &QAbstractItemModel::rowsInserted, this, &DirectoryController::listingChanged);
  connect(&navigation_.listing(), &QAbstractItemModel::rowsRemoved, this, &DirectoryController::listingChanged);
  connect(&navigation_.listing(), &QAbstractItemModel::modelReset, this, &DirectoryController::listingChanged);
  connect(&navigation_.listing(), &QAbstractItemModel::layoutChanged, this, &DirectoryController::listingChanged);
  connect(&navigation_.listing(), &QAbstractItemModel::dataChanged, this, &DirectoryController::listingChanged);
}
void DirectoryController::invalidatePath(const QString& path) {
  finder_.invalidatePaths({path});
  preview_selection_.invalidate();
}
void DirectoryController::setStatusMessage(const QString& message) {
  if (status_message_ != message) {
    status_message_ = message;
    emit statusMessageChanged();
  }
}
void DirectoryController::setFinderOpen(bool open) {
  if (finder_open_ != open) {
    finder_open_ = open;
    updateInteraction();
    emit finderOpenChanged();
  }
}
void DirectoryController::setTrashView(bool active) {
  if (trash_view_ != active) {
    trash_view_ = active;
    updateHistory();
    updateInteraction();
    emit locationChanged();
  }
}
void DirectoryController::updateHistory() {
  if (back_available_ != canGoBack() || forward_available_ != canGoForward()) {
    back_available_ = canGoBack();
    forward_available_ = canGoForward();
    emit historyChanged();
  }
}
void DirectoryController::updateInteraction() {
  const bool sidebar = sidebarActivationEnabled();
  const bool history = historyNavigationEnabled();
  const bool transfers = transfersEnabled();
  const bool sidebarChanged = sidebar_enabled_ != sidebar;
  if (sidebarChanged || history_enabled_ != history || transfers_enabled_ != transfers) {
    sidebar_enabled_ = sidebar;
    history_enabled_ = history;
    transfers_enabled_ = transfers;
    if (sidebarChanged) {
      devices_->setInteractionEnabled(sidebar);
    }
    emit interactionChanged();
  }
}
void DirectoryController::updateDirectoryState() {
  if (scanning_ != scanning() || directory_error_ != directoryError()) {
    scanning_ = scanning();
    directory_error_ = directoryError();
    updateCursor();
    updateInteraction();
    emit directoryStateChanged();
  }
}
void DirectoryController::updateCursor(bool listingChanged) {
  const auto path = cursorPath();
  const bool moved = cursor_row_ != cursorRow() || cursor_path_ != path;
  cursor_row_ = cursorRow();
  cursor_path_ = path;
  if (moved || listingChanged) {
    syncPreviewTarget();
  }
  if (moved) {
    emit cursorChanged();
  }
}
bool DirectoryController::sidebarActivationEnabled() const {
  return vim_.currentMode() == VimModeController::Mode::Normal && !tasks_.hasPrompt() && !quickLookOpen();
}
void DirectoryController::open(const QString& path, const QString& fallbackReason) {
  if (path == QStringLiteral("trash:/")) {
    setTrashView(true);
    tasks_.scanTrash();
    return;
  }
  openInternal(path, fallbackReason, /*restoreName=*/{}, /*recordHistory=*/true);
}
void DirectoryController::activateBreadcrumb(int index) {
  if (!sidebarActivationEnabled()) {
    return;
  }
  const auto path = navigation_.breadcrumbPath(index);
  if (!path.isEmpty()) {
    open(QFile::decodeName(path));
  }
}
bool DirectoryController::acceptFinderResult(int row) {
  const auto native = finder_.nativePathAt(row);
  if (!HolonightFileBrowser::absoluteNativePath(native)) {
    return false;
  }
  struct stat entry{};
  if (::stat(native.constData(), &entry) != 0 || S_ISDIR(entry.st_mode) != finder_.isDirectoryAt(row)) {
    const auto path = QFile::decodeName(native);
    if (QFile::encodeName(path) == native) {
      finder_.reportMissing(path);
    } else {
      finder_.invalidatePaths({finder_.rootPath()});
    }
    return false;
  }
  const bool directory = S_ISDIR(entry.st_mode);
  const auto slash = native.lastIndexOf('/');
  const auto folder = directory ? native : native.left(slash == 0 ? 1 : slash);
  const auto path = QFile::decodeName(folder);
  if (QFile::encodeName(path) != folder) {
    return false;
  }
  if (directory) {
    open(path);
  } else {
    const auto name = native.mid(slash + 1);
    if (name.isEmpty() || (name.startsWith('.') && !listing()->hiddenVisible())) {
      return false;
    }
    openInternal(path, {}, operationPath(name), true);
  }
  pending_finder_selection_ = FinderSelection{
      .native = native,
      .query = finder_.publishedQuery(),
      .directory = directory,
  };
  return true;
}
void DirectoryController::openInternal(const QString& requestedPath, const QString& fallbackReason,
                                       const QString& restoreName, bool recordHistory) {
  if (trash_view_) {
    setTrashView(false);
  }
  navigation_.openInternal(requestedPath, fallbackReason, restoreName, recordHistory);
}
bool DirectoryController::historyNavigationEnabled() const { return sidebarActivationEnabled() && !finder_open_; }
bool DirectoryController::canGoUp() const {
  return !trash_view_ && !currentPath().isEmpty() && !QDir(currentPath()).isRoot();
}
void DirectoryController::goUp() {
  takeCount();
  if (historyNavigationEnabled() && canGoUp()) {
    navigateParent();
  }
}
void DirectoryController::setIconView(bool icons) {
  if (!transfersEnabled() || icons == icon_view_) {
    return;
  }
  const QPersistentModelIndex source = navigation_.currentSourceIndex();
  icon_view_ = icons;
  navigation_.restoreCursor(source);
  editing_.presentationChanged();
  emit iconViewChanged();
  updateCursor();
}
void DirectoryController::setGridDimensions(int columns, int rows) {
  const int width = qMax(1, columns);
  viewport_rows_ = qMax(1, rows);
  if (grid_columns_ != width) {
    grid_columns_ = width;
    emit gridColumnsChanged();
  }
}
void DirectoryController::selectEntry(int row, int modifiers) {
  if (transfersEnabled() && row >= 0 && row < listing()->rowCount()) {
    const auto keys = Qt::KeyboardModifiers::fromInt(static_cast<Qt::KeyboardModifiers::Int>(modifiers));
    vim_.selection()->pointer(row, keys.testFlag(Qt::ControlModifier), keys.testFlag(Qt::ShiftModifier));
    setCursorRow(row);
  }
}
void DirectoryController::activateEntry(int row) {
  if (historyNavigationEnabled()) {
    openEntry(row);
  }
}
void DirectoryController::goBack() {
  takeCount();  // a click always means one step, whatever digits were typed (REQ-F-033)
  traverseHistory(-1, 1);
}
void DirectoryController::goForward() {
  takeCount();
  traverseHistory(1, 1);
}
void DirectoryController::navigateHistoryBack() { traverseHistory(-1, takeCount()); }
void DirectoryController::navigateHistoryForward() { traverseHistory(1, takeCount()); }
void DirectoryController::traverseHistory(int direction, int count) {
  if (trash_view_ && direction < 0 && historyNavigationEnabled()) {
    setTrashView(false);
    return;
  }
  if (!trash_view_) {
    navigation_.traverseHistory(direction, count);
  }
}
void DirectoryController::cancelPendingRestore() { navigation_.cancelPendingRestore(); }
void DirectoryController::maybeApplyPendingRestore() {
  navigation_.maybeApplyPendingRestore();
  if (!pending_finder_selection_ || navigation_.model().scanning()) {
    return;
  }
  const auto selection = std::exchange(pending_finder_selection_, std::nullopt);
  if (!directoryError().isEmpty()) {
    return;
  }
  const auto selected = selection->directory
                            ? QFile::encodeName(currentPath())
                            : listing()->index(cursorRow(), 0).data(DirectoryModel::NativePathRole).toByteArray();
  if (selected == selection->native) {
    finder_.recordSelection(selected, selection->directory, selection->query);
  }
}
void DirectoryController::navigateInto(int proxyRow) { navigation_.navigateInto(proxyRow); }
void DirectoryController::navigateParent() { navigation_.navigateParent(); }
void DirectoryController::openEntry(int proxyRow) { navigation_.openEntry(proxyRow); }
void DirectoryController::toggleHidden() {
  if (vim_.currentMode() != VimModeController::Mode::Insert) {
    navigation_.listing().setHiddenVisible(!navigation_.listing().hiddenVisible());
  }
}
void DirectoryController::toggleSortDirection() {
  takeCount();
  if (vim_.currentMode() != VimModeController::Mode::Insert) {
    navigation_.listing().setSortDescending(!navigation_.listing().sortDescending());
  }
}

void DirectoryController::setCursorRow(qint64 row) { navigation_.setCursorRow(row); }
bool DirectoryController::canPreviewSelection() const { return preview_selection_.canPreviewSelection(); }
bool DirectoryController::matchesNativePath(const QModelIndex& entry, const QString& path) {
  return QFile::encodeName(path) == entry.data(DirectoryModel::NativePathRole).toByteArray();
}
void DirectoryController::copyCursorPath() {
  const auto path = navigation_.cursorPath();
  if (path.isEmpty()) {
    return;
  }
  const auto entry = navigation_.currentSourceIndex();
  if (entry.isValid() && !matchesNativePath(entry, path)) {
    setStatusMessage(tr("Cannot copy this path because its name cannot be represented exactly."));
    return;
  }
  if (auto* clipboard = QGuiApplication::clipboard(); clipboard != nullptr) {
    clipboard->setText(path);
  }
  setStatusMessage(tr("Copied path: %1").arg(path));
}
QString DirectoryController::cursorPath() const {
  auto path = navigation_.cursorPath();
  const QString home = QDir::cleanPath(QDir::homePath());
  if (path == home) {
    return QStringLiteral("~/");
  }
  if (home != QLatin1String("/") && path.startsWith(home + u'/')) {
    return QStringLiteral("~") + path.mid(home.size());
  }
  return path;
}
QString DirectoryController::entryNameAt(int proxyRow) const { return navigation_.entryNameAt(proxyRow); }
void DirectoryController::beginRename(VimModeController::InsertKind kind) { editing_.beginRename(kind); }
void DirectoryController::beginCreate(VimModeController::InsertKind kind) { editing_.beginCreate(kind); }

QStringList DirectoryController::collectVisualSelectionPaths() const {
  QStringList paths;
  for (const auto& path : vim_.selection()->selected()) {
    paths.append(operationPath(path));
  }
  return paths;
}
void DirectoryController::yankOrCut(bool cut, bool wholeVisualSelection) {
  QStringList paths;
  if (vim_.selectedCount() > 0) {
    paths = collectVisualSelectionPaths();
  } else {
    const auto path = navigation_.currentSourceIndex().data(DirectoryModel::NativePathRole).toByteArray();
    if (!path.isEmpty() && entryNameAt(cursorRow()) != u"..") {
      paths = {operationPath(path)};
    }
  }
  if (wholeVisualSelection || vim_.selectedCount() > 0) {
    vim_.exitVisual();
  }
  if (paths.isEmpty()) {
    return;
  }
  register_.paths = paths;  // REQ-F-005: silently overwrites whatever was registered before
  register_.cut = cut;
  emit clipboardChanged();
}
void DirectoryController::pasteRegister() {
  if (register_.paths.isEmpty() || navigation_.currentPath().isEmpty()) {
    return;
  }
  const auto paths = register_.paths;
  const bool cut = register_.cut;
  if (cut) {
    register_.clear();  // REQ-F-008: cleared synchronously with this keypress, not on completion
    emit clipboardChanged();
    tasks_.enqueueMove(paths, navigation_.currentPath());
  } else {
    tasks_.enqueueCopy(paths, navigation_.currentPath());
  }
}
void DirectoryController::requestTrash(bool wholeVisualSelection) {
  QStringList paths;
  if (vim_.selectedCount() > 0) {
    paths = collectVisualSelectionPaths();
  } else {
    const auto path = navigation_.currentSourceIndex().data(DirectoryModel::NativePathRole).toByteArray();
    if (!path.isEmpty() && entryNameAt(cursorRow()) != u"..") {
      paths = {operationPath(path)};
    }
  }
  if (wholeVisualSelection || vim_.selectedCount() > 0) {
    vim_.exitVisual();
  }
  if (paths.isEmpty()) {
    return;
  }
  tasks_.requestTrashConfirmation(paths);  // REQ-F-016: unconditional, single vs. VISUAL alike
}
void DirectoryController::updateInsertText(const QString& text) { editing_.updateInsertText(text); }
void DirectoryController::commitInsertEditing() { editing_.commitInsertEditing(); }
void DirectoryController::cancelInsertEditing() { editing_.cancelInsertEditing(); }
void DirectoryController::syncSelection() {
  QList<QByteArray> visible;
  QList<QByteArray> ineligible;
  for (int row = 0; row < listing()->rowCount(); ++row) {
    const auto index = listing()->index(row, 0);
    const auto nativePath = index.data(DirectoryModel::NativePathRole).toByteArray();
    visible.append(nativePath);
    if (index.data(DirectoryModel::NameRole).toString() == u".." || nativePath.isEmpty()) {
      ineligible.append(nativePath);
    }
  }
  vim_.selection()->setVisibleEntries(visible, ineligible);
  QList<QByteArray> available;
  for (int row = 0; row < navigation_.model().rowCount(); ++row) {
    available.append(navigation_.model().index(row, 0).data(DirectoryModel::NativePathRole).toByteArray());
  }
  vim_.selection()->reconcile(available, !scanning() && directoryError().isEmpty());
}
void DirectoryController::listingChanged() {
  invalidateContext();
  syncSelection();
  editing_.listingChanged();
  updateCursor(true);
}
void DirectoryController::ensureSearchCurrent() { editing_.ensureSearchCurrent(); }
void DirectoryController::updateSearchQuery(const QString& query) { editing_.updateSearchQuery(query); }
void DirectoryController::commitSearchEditing() { editing_.commitSearchEditing(); }
void DirectoryController::cancelSearchEditing() { editing_.cancelSearchEditing(); }
void DirectoryController::resetForNavigation() {
  pending_finder_selection_.reset();
  editing_.resetForNavigation();
  commands_.reset();
  preview_selection_.setQuickLookOpen(false);
}
void DirectoryController::syncPreviewTarget() { preview_selection_.syncPreviewTarget(); }

void DirectoryController::activateBookmark(int placesRow) { navigation_.activateBookmark(placesRow); }
void DirectoryController::handleBookmarkRecheckResolved(quint64 placeId, const QString& path, bool available) {
  navigation_.handleBookmarkRecheckResolved(placeId, path, available);
}
void DirectoryController::openRestoreCandidate(const QString& path) { navigation_.openRestoreCandidate(path); }
void DirectoryController::handleRestoreValidated(const QString& path, RestoreOutcome outcome) {
  navigation_.handleRestoreValidated(path, outcome);
}
void DirectoryController::shutdown() {
  lifecycle_.shutdown();
  updateDirectoryState();
  updateInteraction();
}

int DirectoryController::takeCount() { return commands_.takeCount(); }
bool DirectoryController::handleKey(const QString& key) {
  const auto mode = vim_.currentMode();
  if (transfersEnabled()) {
    if (key == u"Ctrl+V") {
      vim_.selection()->beginMark(cursorRow());
      return true;
    }
    if (key == u"Escape" && (vim_.selectedCount() > 0 || mode == VimModeController::Mode::Mark)) {
      vim_.exitVisual();
      return true;
    }
    if (mode == VimModeController::Mode::Mark && key == u" ") {
      vim_.selection()->toggle(cursorRow());
      return true;
    }
    if (mode == VimModeController::Mode::Mark && (key == u"v" || key == u"V")) {
      vim_.enterVisual(cursorRow());
      return true;
    }
  }
  const auto command = commands_.route(key, {
                                                .mode = vim_.currentMode(),
                                                .prompt = tasks_.promptKind(),
                                                .quick_look_open = quickLookOpen(),
                                                .can_preview = canPreviewSelection(),
                                                .icon_view = icon_view_,
                                                .vim_navigation = input_preferences_.vimNavigation(),
                                            });
  execute(command);
  return command.consumed;
}
void DirectoryController::execute(const FileCommand& command) {
  using Kind = FileCommand::Kind;
  switch (command.kind) {
    case Kind::None:
      break;
    case Kind::Move:
    case Kind::MoveHorizontal:
    case Kind::First:
    case Kind::Last:
    case Kind::Page:
    case Kind::HalfPage: {
      setCursorRow(Holonight::navigationTarget(cursorRow(),
                                               {.command = navigationMotion(command), .count = qAbs(command.count)},
                                               {
                                                   .count = listing()->rowCount(),
                                                   .columns = icon_view_ ? grid_columns_ : 1,
                                                   .viewportHeight = static_cast<qreal>(viewport_rows_),
                                                   .rect = {},
                                               }));
      break;
    }
    case Kind::ToggleHidden:
      toggleHidden();
      break;
    case Kind::ToggleSort:
      toggleSortDirection();
      break;
    case Kind::Parent:
      navigateParent();
      break;
    case Kind::Open:
      openEntry(cursorRow());
      break;
    case Kind::ToggleQuickLook:
    case Kind::CloseQuickLook:
      preview_selection_.setQuickLookOpen(command.kind == Kind::ToggleQuickLook && !quickLookOpen());
      break;
    case Kind::MoveQuickLookLine:
      // Only the viewer's current line moves; the listing did not change, so keep the same target.
      preview_.moveCurrentLine(command.count);
      break;
    case Kind::SwapVisualEnd: {
      const int target = vim_.visualAnchorRow();
      vim_.swapVisualEnds();
      setCursorRow(target);
      break;
    }
    case Kind::CommandPalette:
      emit commandPaletteRequested();
      break;
    case Kind::FindFile:
      emit finderRequested(false);
      break;
    case Kind::ChangeDirectory:
      emit finderRequested(true);
      break;
    case Kind::Visual:
      cancelPendingRestore();
      if (listing()->rowCount() == 0) {
        break;
      }
      vim_.enterVisual(cursorRow());
      break;
    case Kind::ExitVisual:
      vim_.exitVisual();
      break;
    case Kind::RenamePrepend:
      beginRename(VimModeController::InsertKind::Prepend);
      break;
    case Kind::RenameAppend:
      beginRename(VimModeController::InsertKind::Append);
      break;
    case Kind::CreateBelow:
      beginCreate(VimModeController::InsertKind::CreateBelow);
      break;
    case Kind::CreateAbove:
      beginCreate(VimModeController::InsertKind::CreateAbove);
      break;
    case Kind::Search:
      editing_.beginSearch();
      break;
    case Kind::NextMatch:
    case Kind::PreviousMatch: {
      ensureSearchCurrent();
      const int row = vim_.advanceSearchMatch(cursorRow(), command.kind == Kind::NextMatch);
      if (row >= 0) {
        setCursorRow(row);
      }
      break;
    }
    case Kind::Yank:
      yankOrCut(false, command.visual);
      break;
    case Kind::Cut:
      yankOrCut(true, command.visual);
      break;
    case Kind::Trash:
      requestTrash(command.visual);
      break;
    case Kind::Paste:
      pasteRegister();
      break;
    case Kind::Skip:
      tasks_.resolveConflict(TaskManager::ConflictResolution::Skip, tasks_.promptId());
      break;
    case Kind::Overwrite:
      tasks_.resolveConflict(TaskManager::ConflictResolution::Overwrite, tasks_.promptId());
      break;
    case Kind::AutoRename:
      tasks_.resolveConflict(TaskManager::ConflictResolution::AutoRename, tasks_.promptId());
      break;
    case Kind::CancelConflict:
      tasks_.resolveConflict(TaskManager::ConflictResolution::Cancel, tasks_.promptId());
      break;
    case Kind::ConfirmTrash:
      tasks_.respondToTrashConfirm(command.count != 0, tasks_.promptId());
      break;
  }
}

bool DirectoryController::transfersEnabled() const {
  const auto mode = vim_.currentMode();
  return !trash_view_ &&
         (mode == VimModeController::Mode::Normal || mode == VimModeController::Mode::Visual ||
          mode == VimModeController::Mode::Mark) &&
         !tasks_.hasPrompt() && !quickLookOpen() && !finder_open_ && !lifecycle_.started() &&
         directoryError().isEmpty();
}
QString DirectoryController::dragUriList(int row) const {
  if (!transfersEnabled()) {
    return {};
  }
  const auto source = navigation_.listing().index(row, 0);
  if (!source.isValid() || source.data(DirectoryModel::NativePathRole).toByteArray().isEmpty() ||
      entryNameAt(row) == u"..") {
    return {};
  }
  QStringList paths;
  if (vim_.isRowSelected(row)) {
    paths = collectVisualSelectionPaths();
  } else {
    paths.append(operationPath(source.data(DirectoryModel::NativePathRole).toByteArray()));
  }
  QString result;
  for (const auto& path : paths) {
    result +=
        QString::fromLatin1(HolonightFileBrowser::localUrl(operationBytes(path)).toEncoded()) + QStringLiteral("\r\n");
  }
  return result;
}
QString DirectoryController::dropDestination(int row) const {
  const auto index = navigation_.listing().index(row, 0);
  if (index.isValid() && index.data(DirectoryModel::IsDirRole).toBool()) {
    const auto path = index.data(DirectoryModel::PathRole).toString();
    if (!path.isEmpty()) {
      return path;
    }
  }
  return currentPath();
}
bool DirectoryController::submitDrop(const QList<QUrl>& urls, int row, int action) {
  if (!transfersEnabled()) {
    return false;
  }
  const auto paths = FileTransfer::localPaths(urls);
  if (paths.isEmpty()) {
    return false;
  }
  const auto index = navigation_.listing().index(row, 0);
  if (row != -1 && !index.isValid()) {
    return false;
  }
  const auto destination = index.data(DirectoryModel::IsDirRole).toBool()
                               ? index.data(DirectoryModel::NativePathRole).toByteArray()
                               : QFile::encodeName(currentPath());
  if (!HolonightFileBrowser::absoluteNativePath(destination)) {
    return false;
  }
  return FileTransfer::submit(tasks_, paths, operationPath(destination), action);
}
