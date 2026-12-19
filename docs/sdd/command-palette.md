# Files command palette

The palette temporarily owns keyboard input in normal browsing. The listing
routes colon through FileCommandRouter. Other panels handle unconsumed colon
text in the window layout. Ctrl+Shift+P uses the same eligibility check.
Opening clears counts and partial sequences without changing the editing mode.

FilesCommands binds existing actions to stable IDs. Finder commands use
PathFinderPopup.start after dismissal. In Trash only fullscreen and close are
available. The palette cannot open during editing, selection modes, Quick Look,
finder use or exclusive prompts. New task prompts take priority.

Both the window shortcuts and WindowEventFilter respect palette visibility.
Ctrl+C copies selected query text, including while tasks are running. Escape
restores browsing focus and the usual task cancellation shortcut.

For native acceptance, try both profiles and keyboard layouts that produce
colon with and without Shift. Check listing, sidebar and breadcrumb focus,
a narrow window, both finders, and dismissal without moving the cursor.
Use disposable files for the task cancellation check.
