# M2 bookmark management

## Ownership and compatibility

Files owns the version 1 document at the existing XDG data path. Config owns
source-preserving patches and locked replacement. Only the bookmark file is
watched. Home and the configured XDG destinations remain reserved even when
a failed availability check hides a row. Trash and Devices stay independent.

BookmarkStore parses the exact snapshot through the existing TOML adapter.
It retains the original path spelling, explicit name and document position
beside the cleaned destination. The editor filters duplicates in source order
and prepares changes against all document rows. A move rotates the later
visible entry before its neighbor so an earlier hidden duplicate cannot take
precedence. Removing the first occurrence can reveal a previously hidden one.
No destination is created, deleted, resolved through symlinks or required to
be online.

## Editing and reload

BookmarkEditor owns one committed state, an optional draft and the last disk
snapshot presented for conflict review. Production loads and saves run on
the thread pool. A context-bound continuation delivers results. The injected
model constructor loads fixtures synchronously so availability checks remain
independently controllable.

The shared DocumentWatcher follows missing parents and replacement. A pending
draft freezes its original mapping. Save checks current disk contents under
the writer lock. Changes to unrelated keys merge. Identical collections
converge. A different collection presents the three ordered values. Keep Mine
uses the reviewed collection as a conditional baseline. Reload from Disk
discards the draft and rereads. Cancel abandons the operation. A failed write
allows retry. A failed directory sync adopts the replaced file and warns.
Queued notifications trigger a fresh read before another action. Exact
revision equality suppresses redundant model resets.

An invalid document suspends editing and leaves valid rows in place.
Documents over 64 KiB use the original reader in read-only mode. Missing files
stay absent until the first addition. The final removal retains version 1.

## Interaction and acceptance

The sidebar menu captures the cleaned destination and document generation.
Availability callbacks use a separate place ID, retained only for a surviving
destination. The existing navigator reconciles its path identity on reset.
List and Grid use the M1 selection token and native-byte round-trip check.
The dialog shares the existing popup input guard and restores panel focus.

Run portable BookmarkEditing, PlacesModel, PlacesWindow, BookmarkStore,
ContextMenu, navigation and XDG tests with the installed Config package.
Run container integration with local providers. Manually check pointer and
keyboard menus, cancellation, focus, long lists at fractional scales, offline
destinations, external edits and repeated conflicts in two running instances.
