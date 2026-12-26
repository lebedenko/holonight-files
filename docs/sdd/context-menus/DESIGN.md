# M1 design — Context menus

**Approved** · [Requirements](SPEC.md) · [Implementation tasks](TASKS.md)

One window owns one reusable menu. The active presentation supplies a hit and
a popup anchor. C++ resolves operation targets and checks availability. The
existing command and task paths retain responsibility for side effects.
All interfaces are local to Files.

## Target lifecycle (REQ-F-001–004, REQ-F-010, REQ-C-001)

1. Check input ownership before changing selection. Pass an explicit invocation
   kind (entry, background or keyboard) and a proxy row where relevant to
   `DirectoryController::beginContext`. A failed entry lookup aborts the
   request. Only an intentional background hit clears the selection.
2. Resolve keyboard requests from the selection, then cursor, then background.
   Use the existing selection session to preserve a selected set including
   its VISUAL anchor or MARK membership. For an unselected entry leave the
   old selection mode, clear the set and focus that row. On background leave
   selection mode without making the retained cursor an operation target.
   For a single selected item with a different cursor, resolve cursor-based
   actions against the selected item before execution.
3. After selection changes settle, capture the displayed directory, listing
   revision, context kind, target and selected native paths in C++. Use
   `DirectoryModel::NativePathRole` and existing operation byte conversions.
   Rows are transient. Display names can collide after decoding. Exclude
   placeholders and protect the parent entry from mutation.
4. Return an opaque generation number to the menu. Expose typed action IDs
   through a Q_ENUM. QML selects the applicable menu using `contextCount`
   (inactive −1, background 0, single 1, multiple 2 or more). Bind preview
   availability and paste eligibility to `contextPreview` and `hasClipboardFiles`.
   Notify QML on eligibility changes, including register writes and clears. Keep translated labels and presentation order in QML.
5. Invalidate on navigation, listing refresh/reset, changed targets, selection
   change, presentation replacement or loss of browsing ownership. Close the
   popup and reject callbacks with an old generation, including after reopening.
   Thumbnail-only updates need no invalidation.
6. On trigger, `invokeContextAction(generation, action)` checks the generation,
   current directory, native identities, selection, input guards and action
   eligibility again. Consume the request once before dispatch so resulting
   model signals cannot retrigger it. Dismissal cancels only its own generation.
   Keep activation valid through the menu item's trigger signal even when
   popup closing begins first. Test both cancellation and action ordering.

This protects against stale UI references. Filesystem races after submission
remain subject to existing worker checks and error reporting.

## Command routing (REQ-F-005–007, REQ-C-001–002)

Construct typed commands directly. Simulated keystrokes would depend on the
profile, pending Vim prefixes and counts. Reset pending router state on open.

| Menu choice | Existing path |
| --- | --- |
| Open, Quick Look | `DirectoryController::execute` with `Open` or `ToggleQuickLook`, using current preview eligibility |
| Copy, Cut, Move to Trash | `Yank`, `Cut`, `Trash` with validated selection semantics and existing confirmation |
| Copy Path | `copyCursorPath()` with its exact representation check and system text clipboard |
| Paste | `Paste` using `ClipboardRegister` and the current directory, preserving synchronous cut clearing |
| Rename | Existing rename command and `EditingSession::beginRename` |
| New File, New Folder | Existing create placement and `EditingSession::beginCreate` with explicit intent |
| Show Hidden Files, Reverse Name Sort | `ToggleHidden`, `ToggleSort` |
| View → List / Grid | `setIconView(false/true)` using the same preference path as the view controls |

Add a creation intent independent of above/below placement. Default keyboard
commands to automatic intent. Carry file or folder intent through the insert
session and apply the same validation on entry, edits and commit. Preserve
`validateName` normalization and errors. A plain folder name creates a
directory. For New File, reject a directory suffix with correctable feedback
to avoid silently changing the requested type. Reset intent with insert state
on cancellation, completion or navigation. Keep rename and keyboard suffix
interpretation unchanged. Reuse existing commit actions and error recovery.

## Presentation and input (REQ-F-003–004, REQ-F-008–009, REQ-NF-001, REQ-C-002)

- Host `FilesContextMenu.qml` in `Main.qml`. Register it with the Files QML
  module. Import runtime `QtQuick.Controls as Controls` and explicit
  `Holonight.Core` and `Holonight.Controls`. Use `Controls.Menu`,
  `Controls.MenuItem` and `Controls.MenuSeparator`, including the View submenu.
  Bind checked states to current settings. Render shortcut hints only for
  valid profile bindings without registering duplicate shortcuts. Use
  translated text, existing theme icons and inherited typography. Keep
  normal accessible roles and focus indicators. Omit empty groups.
- Forward requests through `DirectoryListing.qml`. In `ListPresentation.qml`
  and `IconPresentation.qml` use secondary-button-only handling. Map viewport
  coordinates to content coordinates once. Distinguish List header background
  from interactive controls. Reuse Grid rectangle selection's inset hit test,
  since `indexAt` alone includes gaps. Leave primary handlers, wheel events,
  drag thresholds and drop targeting unchanged.
- Map the pointer or visible focused delegate into popup-parent coordinates.
  Use a visible selection member or viewport anchor if the target is offscreen.
  Keep the popup and submenu reachable at viewport edges through Controls
  positioning and height constraints. Avoid retaining recycled delegates.
- Route Menu and Shift+F10 once from browsing focus. Combine existing window
  guards with editor, Quick Look, finder, palette, prompt and drag state.
  During popup ownership guard all relevant `Main.qml` shortcuts, listing key
  routes and `WindowEventFilter` interception. Suppress history press and
  release and let Controls process menu navigation, Escape and dismissal.
- Give task prompts priority over both menu levels. On close, call the active
  presentation's `focusListing()` only if browsing still owns focus. Avoid
  delayed focus restoration stealing input from an editor, destination dialog,
  Quick Look or confirmation. Resolve the active view again after a view switch.

## Trash (REQ-F-001–004, REQ-F-007–010)

Use `TrashView.qml` to resolve a single current row or clear it for background.
Keep the entry index paired with a revision incremented on `trashChanged`.
Invalidate on revision, view or current-row changes. Check this pair and
`ready` (idle, no prompt, no scan) before calling existing handlers. Empty
Trash also requires a nonempty model. Share handlers with the existing buttons.

Restore uses `TaskManager::restoreTrash(index)`. Restore To… uses
`chooseDestination` and the existing destination overload. Carry the revision
through destination selection so a stale index cannot restore a replacement.
Preserve alternative destination requests. Delete Permanently and Empty Trash
use `deleteTrash` and `emptyTrash` with existing confirmation prompts.
No menu action may answer its own confirmation or invoke a worker directly.
