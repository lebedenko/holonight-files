#include "directory_controller.h"

#include <QFile>

#include <HolonightFileBrowser/native_path.h>
#include <limits>

namespace {
int keyboardTarget(DirectoryController& controller) {
  const auto* vim = controller.vim();
  if (vim->selectedCount() == 0 || vim->isRowSelected(controller.cursorRow())) {
    return controller.cursorRow();
  }
  for (int row = 0; row < controller.visibleEntryCount(); ++row) {
    if (vim->isRowSelected(row)) {
      return row;
    }
  }
  return -1;
}
}  // namespace

void DirectoryController::invalidateContext() {
  if (context_.token != 0) {
    context_ = {};
    emit contextChanged();
  }
}

void DirectoryController::cancelContext(int token) {
  if (token == context_.token) {
    invalidateContext();
  }
}

int DirectoryController::beginContext(ContextSource source, int row) {
  invalidateContext();
  if (!transfersEnabled() || currentPath().isEmpty()) {
    return 0;
  }
  commands_.reset();
  if (source == ContextSource::Keyboard) {
    row = keyboardTarget(*this);
    if (row < 0) {
      return 0;
    }
    if (visibleEntryCount() == 0 || entryNameAt(row) == u"..") {
      source = ContextSource::Background;
    }
  }
  const bool background = source == ContextSource::Background;
  if (!background && (row < 0 || row >= visibleEntryCount() || entryNameAt(row) == u".." ||
                      listing()->index(row, 0).data(DirectoryModel::NativePathRole).toByteArray().isEmpty())) {
    return 0;
  }
  if (background || !vim_.isRowSelected(row)) {
    vim_.exitVisual();
    if (!background) {
      setCursorRow(row);
    }
  } else if (vim_.selectedCount() == 1 && row != cursorRow()) {
    setCursorRow(row);
  }
  if (next_context_ == std::numeric_limits<int>::max()) {
    next_context_ = 0;
  }
  context_ = {
      .token = ++next_context_,
      .count = background ? 0 : qMax(1, vim_.selectedCount()),
      .directory = currentPath(),
      .target = background ? QByteArray{}
                           : navigation_.currentSourceIndex().data(DirectoryModel::NativePathRole).toByteArray(),
      .selection = selection()->selected(),
  };
  emit contextChanged();
  return context_.token;
}

bool DirectoryController::contextBookmark() const {
  if (context_.count == 0) {
    return !BookmarkStore::resolvePath(context_.directory).isEmpty();
  }
  return context_.count == 1 && navigation_.currentSourceIndex().data(DirectoryModel::IsDirRole).toBool() &&
         HolonightFileBrowser::absoluteNativePath(context_.target) &&
         QFile::encodeName(QFile::decodeName(context_.target)) == context_.target;
}

bool DirectoryController::contextPreview() const {
  return context_.count == 1 && !navigation_.currentSourceIndex().data(DirectoryModel::IsDirRole).toBool() &&
         canPreviewSelection();
}

bool DirectoryController::invokeContextAction(int token, ContextAction action) {
  if (token == 0 || context_.token != token || !transfersEnabled() || context_.directory != currentPath() ||
      context_.selection != selection()->selected() ||
      (context_.count > 0 &&
       context_.target != navigation_.currentSourceIndex().data(DirectoryModel::NativePathRole).toByteArray())) {
    return false;
  }
  using Action = ContextAction;
  using Kind = FileCommand::Kind;
  if (action == Action::AddBookmark) {
    if (!contextBookmark()) {
      return false;
    }
    auto path = context_.count == 0 ? currentPath() : QFile::decodeName(context_.target);
    invalidateContext();
    auto* editor = places_.bookmarks();
    return editor->begin(editor->generation(), {}, BookmarkEditor::Action::Add, path);
  }
  const int count = context_.count;
  const bool preview = contextPreview();
  invalidateContext();
  if (count == 0) {
    switch (action) {
      case Action::NewFile:
      case Action::NewFolder:
        editing_.beginCreate(VimModeController::InsertKind::CreateBelow,
                             action == Action::NewFile ? VimModeController::CreationIntent::File
                                                       : VimModeController::CreationIntent::Folder);
        return true;
      case Action::Paste:
        if (!hasClipboardFiles()) {
          return false;
        }
        execute({.kind = Kind::Paste});
        return true;
      case Action::ShowHidden:
        execute({.kind = Kind::ToggleHidden});
        return true;
      case Action::ReverseSort:
        execute({.kind = Kind::ToggleSort});
        return true;
      case Action::ListView:
      case Action::GridView:
        setIconView(action == Action::GridView);
        return true;
      default:
        return false;
    }
  }
  switch (action) {
    case Action::Cut:
      execute({.kind = Kind::Cut});
      return true;
    case Action::Copy:
      execute({.kind = Kind::Yank});
      return true;
    case Action::MoveToTrash:
      execute({.kind = Kind::Trash});
      return true;
    default:
      break;
  }
  if (count != 1) {
    return false;
  }
  switch (action) {
    case Action::Open:
      execute({.kind = Kind::Open});
      return true;
    case Action::QuickLook:
      if (!preview) {
        return false;
      }
      execute({.kind = Kind::ToggleQuickLook});
      return true;
    case Action::CopyPath:
      copyCursorPath();
      return true;
    case Action::Rename:
      vim_.exitVisual();
      execute({.kind = Kind::RenamePrepend});
      return true;
    default:
      return false;
  }
}
