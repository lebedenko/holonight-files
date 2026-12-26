# M1 requirements — Context menus

[Roadmap](../../ROADMAP.md) · [Design](DESIGN.md) · [Tasks and acceptance](TASKS.md)

M1 makes existing operations discoverable from the listing and Trash.
The following interaction contract applies to both Standard and Vim profiles.

## Actions

Each populated table cell is a group. Insert a separator between adjacent nonempty groups.
The single-entry menu applies to a file or folder unless qualified.

| Single entry | Multiple entries | Directory background |
| --- | --- | --- |
| Open, Quick Look (supported files only) | | New Folder, New File |
| Cut, Copy, Copy Path | Cut, Copy | Paste |
| Rename | | Show Hidden Files, Reverse Name Sort, View → List / Grid |
| Move to Trash | Move to Trash | |

| Trash entry | Trash background |
| --- | --- |
| Restore, Restore To… | Empty Trash |
| Delete Permanently | |

### REQ-F-001 — Action availability

The menu shall show exactly the applicable groups above with unavailable actions disabled.

**Check** Compare ordered actions and separators for a supported file, an unsupported
file, a folder, a mixed selection, empty and populated directories and both Trash
contexts. An empty register disables Paste. Empty Trash is disabled with zero entries.

### REQ-F-002 — Entry targeting

When the user right-clicks an entry, Files shall preserve the selection if it
contains that entry and otherwise target only the clicked entry.

**Check** In VISUAL and MARK select A and B, then right-click B and copy both.
Repeat with C outside the selection and verify only C reaches the register.
In Trash right-click a different row and verify the new row is selected.

### REQ-F-003 — Background targeting

When the user right-clicks empty listing space, Files shall clear active
selection and open the corresponding background menu.

**Check** Start with selected items and try space below rows, List header
background, a Grid gap and blank Trash space. No entry action appears even
if the browsing cursor remains on a row. Repeat with zero entries.

### REQ-F-004 — Keyboard invocation

When the user presses Shift+F10 or the Menu key in the browsing surface, Files
shall target the active selection, falling back to the focused entry and then the background.

**Check** Try both keys in both profiles with a marked set, a lone cursor,
an empty directory and Trash with and without a current row. Activate an
action using only arrow keys and Enter.

### REQ-F-005 — Transfer destination

When the user chooses Paste, Files shall submit the existing register to
the displayed directory.

**Check** Copy A and paste beside a focused subfolder. A appears in the displayed
directory and can be pasted again elsewhere. Cut B, open the subfolder and
paste there. B moves once and the cut register clears.

### REQ-F-006 — Explicit creation

When the user chooses New Folder or New File, Files shall open the inline
editor with that creation intent.

**Check** Enter plain names for both and verify their filesystem types.
Try an invalid name, collision, unwritable parent and cancellation. Verify
existing error handling and placeholder cleanup. Repeat keyboard creation
with and without the directory suffix.

### REQ-F-007 — Operation parity

The menu shall preserve the results and safeguards of existing actions.

**Check** Open a file and folder, preview a supported file, copy a path,
rename and toggle hidden files, name ordering and both views. Compare with
the existing controls. Cancel then confirm Move to Trash, Delete Permanently
and Empty Trash. Verify cancellation leaves all targets intact. Restore one
item to its original location and another through the destination chooser.

### REQ-F-008 — Exclusive input

While inline or search editing, Quick Look, finder, the command palette,
an exclusive prompt or a drag owns input, Files shall suppress context menus.

**Check** Attempt pointer and keyboard invocation in each state. Verify
the original interaction continues without selection changes.

### REQ-F-009 — Dismissal and focus

While a menu is open, Files shall reserve browsing input for the menu.

**Check** Try history buttons, navigation, file commands and window shortcuts.
Verify no underlying command runs. Escape and outside clicks dismiss the menu
and return focus to browsing. Rename gives focus to its editor. An incoming
exclusive task prompt dismisses the menu and receives input immediately.

### REQ-F-010 — Stale actions

If the context becomes stale, then Files shall invalidate the menu and reject
any delayed activation.

**Check** Change directory, replace model rows, change selection or refresh
Trash between opening and activation. Reuse the same row number. Verify
no operation reaches the replacement. Start scanning or a busy task and
verify unavailable Trash actions cannot execute.

### REQ-NF-001 — Presentation and accessibility

The menu shall inherit HoloNight appearance and provide translated labels,
themed icons where available, applicable shortcut hints and accessible keyboard navigation.

**Check** Switch dark and light themes with the menu open. Inspect focus,
checked states, accessible names and disabled items. At fractional scale
in a narrow window open at each corner and reach every action and submenu.

### REQ-C-001 — Native identity

The command path shall retain native filesystem identities through dispatch.

**Check** Create two byte-distinct names with identical display text. Copy,
rename and trash one at a time and verify the other remains untouched.

### REQ-C-002 — Compatibility

Files shall preserve existing keyboard shortcuts and primary pointer interactions.

**Check** Repeat left-click, double-click, scrolling, drag-and-drop, Grid
rectangle selection and modal keyboard workflows in both profiles.

## Boundaries

No new filesystem operation, separate clipboard, direct folder-target paste,
permanent deletion outside Trash, sidebar menus, command palette expansion
or unrelated visual changes. Moving uses Cut followed by Paste. Sidebar
bookmark actions belong to M2.
