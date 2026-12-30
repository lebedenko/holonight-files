# HoloNight Files

For current build, test, container acceptance and provider workflows, see [DEVELOPMENT.md](DEVELOPMENT.md).

A keyboard-driven, Vim-like HoloNight file manager for native Wayland. Stage 1
("Browse a folder") has its implementation and regression coverage in place;
acceptance status is tracked in [browse-folder verification](docs/sdd/browse-folder/VERIFICATION.md). It provides an asynchronously populated, naturally
sorted directory listing with a fixed places sidebar, live filesystem
watching, and NORMAL-mode keyboard navigation (`j`/`k`, count-prefixed
motions, `gg`/`G`, `h`/`l`/Enter, `.` for hidden files, `s` or the Name header to reverse filename sorting).
A thin outline keeps the current entry visible when focus leaves List or Grid.
Modified dates use the local short date and time format. Hover for the full timestamp.
In NORMAL mode the footer shows the filtered item count after scanning, yielding to selection and operation feedback.
The compact List/Icons selector sits 8 px after the breadcrumb frame and changes presentation
for the current session. The selected view has a primary-colored icon, underline and subtle background.
Icons show 64 px image thumbnails or themed icons and two-line filenames, with 8 px between tiles
and around the container edges, including selection and hover backgrounds.
Neither view contains a parent entry. Use the Up button or `h` in List to open the parent folder.
Icons have no line numbers.

Grid view shows supported raster images and SVGs as asynchronous thumbnails in the existing 64 × 64 px icon area. Thumbnails preserve aspect ratio, transparency and image orientation, use the first animation frame, and keep small raster originals at native size. Folders, extensionless and unsupported files retain their icons; icons also remain visible while thumbnails load or if decoding fails. Requests follow display scaling and refreshed file metadata, and only instantiated grid tiles request thumbnails.

AVIF, HEIF, HEIC and HIF previews show the primary SDR still in the grid, sidebar and Quick Look through the sandboxed Images runtime.

In either view, click to select and preview, then double-click or press Enter to
open. In VISUAL mode a click extends the selection and double-click does not
open. The Up button opens the parent and selects the folder just exited.
If a filename cannot be decoded and encoded back to the same bytes, Files
shows a status message and leaves the entry closed to avoid opening a different
file or folder with the same displayed name.
`Ctrl+Shift+C` copies the selected entry’s absolute path, or the current folder’s
path when nothing is selected. If the name cannot be represented exactly,
Files shows a message and leaves the clipboard unchanged.
In Icons, `h`/`l` and Left/Right move one entry, while `j`/`k` and Down/Up move
one displayed grid row; counts repeat movement and Ctrl+U/Ctrl+D move half a
visible page. List keeps its existing Vim mappings. View switching requires
NORMAL mode without a prompt, finder or Quick Look. See the
[icon view design](docs/sdd/icon-view/README.md).

The compact Places sidebar has three sources, in this order: Home; the XDG user
directories declared in `${XDG_CONFIG_HOME:-~/.config}/user-dirs.dirs`
(Desktop, Documents, Downloads, Pictures, Music, Videos, Projects, Templates,
Public — shown only for the ones actually configured, with no fallback if
that file is missing, so `~/Projects` appears only via its own
`XDG_PROJECTS_DIR` entry or a bookmark); and user-managed bookmarks read from
`$XDG_DATA_HOME/holonight/holonight-files/places.toml` (`~/.local/share/...` when
`XDG_DATA_HOME` is unset, empty, or not absolute). Edit XDG directories with
`xdg-user-dirs-update` and restart Files to refresh those entries.

Right-click **Places** or a single folder in List or Grid and choose **Add
Bookmark…**. The listing background offers **Bookmark Current Folder…**.
Right-click a bookmark to rename it, edit its path, move it up or down, or
remove it. Menu and Shift+F10 open the keyboard menu. Clear the display name
to use the folder name. Each action saves immediately. Removing a bookmark
leaves the folder intact.

Files creates `places.toml` on the first addition and watches it for changes.
Concurrent edits to other keys merge automatically. When bookmark changes
conflict, compare the ordered lists before choosing **Reload from Disk**,
**Keep Mine** or **Cancel**. Keep Mine asks again if the collection changes
during review. Invalid documents suspend writes until repaired. Files over
64 KiB remain readable and reloadable in read-only mode.

`places.toml` looks like:

```toml
version = 1

[[bookmarks]]
path = "/mnt/data"
name = "Data Drive"   # optional; defaults to the path's directory name

[[bookmarks]]
path = "~/Projects/side-project"
```

Each bookmark's `path` must be absolute or `~/`-relative; other forms (a bare
relative path, `$VAR` references) are rejected. A missing `places.toml` is
silent. An unparseable file, a missing or wrong `version`, an invalid entry,
or an unknown key each produce one warning on stderr; other valid bookmarks
still load. A directory configured via `user-dirs.dirs` that turns out not to
exist is simply hidden, exactly like a bookmark whose target does not exist
except that a missing bookmark stays listed, shown muted with a warning badge
("unavailable"); activating it re-checks the path and either navigates or
shows a status message, without disturbing the current folder. Two entries
resolving to the same cleaned path are deduplicated (Home, then XDG, then
bookmarks in file order — the first wins); symlinks are never canonicalised
for this comparison. Tab into the sidebar, move with Up/Down or `j`/`k`, and activate with
Enter/Space or a click; activation requires NORMAL mode without a prompt or
Quick Look. Places and Devices share one scroll area and one keyboard cursor, which
crosses between the sections. The scrollbar stays visible while Places and Devices overflow.
Grouped partitions are indented. Hover over the eject icon to see the action. On a partition it unmounts only that partition. On the drive header it safely removes the whole drive.
Hover over a shortened capacity caption to see both amounts. Navigation returns focus to the listing and participates in
history. See the [places sources specification](docs/sdd/places-sources/SPEC.md)
and the prior [Places verification](docs/sdd/places/VERIFICATION.md).
Stage 2 ("Inspect a selection") is also implemented: a docked preview pane
(resizable via a divider next to the listing, down to 220px) shows a rounded
thumbnail sized to the image's aspect ratio (up to 240px tall), the name, a
human-readable type ("JPEG image"), and a Size/Dimensions/Modified table.
Images with EXIF data add a Camera/Lens/Aperture/Exposure/ISO/Focal length
table. Both tables share left-aligned label and value columns. Rows without a value are hidden, and long values wrap instead of being
cut off. The sidebar scrolls vertically when its content exceeds the window height.
Size text matches the listing exactly, and folders show `Dir`. The
sidebar no longer shows text content or permissions; press `Space` to open
Quick Look, a centered card over the dimmed window (at most 92% of it). It opens
for images, Markdown and `text/plain` files, or as a pinned loading view while type detection
is pending. On directories and already classified unsupported types (including JSON), `Space` does nothing. Text is loaded only while Quick Look is open. Images are framed at their own
aspect ratio. Markdown (`text/markdown`, `text/x-markdown`, or `.md`/`.markdown` with plain-text/empty sniffing) gets a wrapped rendered preview using HoloNight styling. Its keyboard scrolling advances one body line; wheel scrolling is available. Only local PNG/JPEG images within the document directory and descendants are authorized; links remain inert. Closing releases the renderer; reopening starts at the top and refresh preserves/clamps scrolling. Both text formats reuse the 100 KiB cap and truncation notice. See the [Markdown cycle](docs/sdd/markdown-quick-look/SPEC.md).

Plain text files get a read-only monospace line viewer with a line-number
gutter and a highlighted current line: at most the first 100 KiB is loaded (the
caption then adds `· truncated`), `LF`, `CRLF` and `CR` all end a line, invalid
UTF-8 shows as `�`, and an empty file shows one empty line. Long lines are clipped,
not wrapped. Unreadable files and undecodable images get a compact icon card with
the error. Below the preview it shows the name, a metadata line
(`6000 × 4000 · 8.3 MB`, the size, or the error) and a close hint.

Quick Look is pinned to the file it was opened on. In a text file `j`/`k` (or
`ArrowDown`/`ArrowUp`) move the current line and the view follows it; the mouse wheel
scrolls without changing it. They never move the listing cursor or switch the
preview to another file, and every other key is ignored. Close with `Space` or
`Escape`, move in the listing, and press `Space` again to view another file. If
the listing changes under the pinned file, Quick Look closes. See the
[Quick Look text viewer spec](docs/sdd/quick-look-text-viewer/SPEC.md) and its
[design](docs/sdd/quick-look-text-viewer/DESIGN.md); the earlier
[Quick Look verification](docs/sdd/quick-look-redesign/VERIFICATION.md) predates the
pinned behavior (its live-update-on-`j`/`k` evidence is superseded) but still records
pending native acceptance.
Quick Look's C++ presentation model owns classification, retained geometry and
decode-size requests; QML supplies measurements and renders the card. See the
[C++ presentation verification](docs/sdd/quick-look-cpp-presentation/VERIFICATION.md).
Shared size formatting, per-engine failed-icon tracking and inspection key routing
also use C++ QML singletons; embedded QML handlers retain presentation and event
acceptance. See [helper migration verification](docs/sdd/javascript-to-cpp/VERIFICATION.md).
See the [info sidebar redesign verification](docs/sdd/info-sidebar-redesign/VERIFICATION.md)
for evidence and pending manual acceptance. Image thumbnails are cached per the
freedesktop Thumbnail Managing Standard in on-demand 128/256/512/1024px tiers
under `$XDG_CACHE_HOME/thumbnails/`. Only the needed tier is generated; adequate
larger entries are reused. Views above 1024px decode directly into memory.
Space is consumed before delegate button activation; Enter/`l` still opens files.
Previews use one verified regular-file descriptor, display-quality image
updates before EXIF, bounded EXIF reads, and a two-entry/64 MiB image cache.
New selections show the icon/loading state until adequate pixels are ready;
resizing retains the current image during upgrades. Small originals stay at native
resolution. See the [sharp previews cycle](docs/sdd/sharp-previews/VERIFICATION.md). Selected-file
changes refresh previews without moving the cursor. See the
[inspection verification](docs/sdd/inspect-selection/VERIFICATION.md) for evidence
and remaining acceptance limitations.
Stage 3 ("Modal editing") adds a Vim-style NORMAL/VISUAL/SEARCH/INSERT mode state
machine. `v`/`V` enters VISUAL for range selection (`j`/`k`/`gg`/`G` extend it, a
status-bar counter tracks the count; no operation consumes the selection yet).
`/` enters SEARCH: a live fuzzy jump-to-match with substring highlighting, `n`/`N`
to cycle committed matches (with wraparound) in NORMAL after `Enter`; SEARCH accepts
literal n/N. `Escape` restores the original entry by filename identity.
In NORMAL mode, `cd` opens Jump to Directory and `ff` opens Find File. Each searches recursively
from Home or the folder visible when the finder opened; choose the root in the popup.
Type a name or path, use Up/Down or `Ctrl+P`/`Ctrl+N` to choose, and press Enter. A file result opens its
parent folder and selects the file by its exact filename bytes. The popup stays open
if the folder cannot be represented exactly or the listing hides the file. Hidden entries are skipped unless Include hidden
is selected; symlinked folders are never traversed. Space-separated terms match
in either order, and uppercase characters make the query case-sensitive.
Compact matches in filename words rank higher. Include a suffix such as `md` or
`.md` to favor a file with that extension.

Successful finder selections can move a close match up the list. Files keeps up to
256 recent queries and native destinations in `$XDG_STATE_HOME/holonight-files/finder-history.json`
(fallback `~/.local/state`). Files and directories learn separately. The preference
weakens each week and expires after four weeks.
Results appear during the initial scan. A completed scan is reused when either finder
reopens or switches between file and directory mode; each root and hidden-path setting
has its own session cache. Closing the popup leaves indexing running; reopening attaches
to the same scan. Home warms after the first frame and its visible file/directory index is
persisted under `$XDG_CACHE_HOME/holonight-files/search/` (fallback `~/.cache`). Cached
results are provisional: every launch refreshes Home in the background. Other roots and
hidden variants remain memory-only. Complete snapshots stay searchable during refresh.
Known edits invalidate overlapping roots; active search debounces changes by 250 ms and
refreshes every five minutes after scan completion. Closed search performs no periodic
refresh. External changes outside watched directories are found by startup or eligible
search refresh. Corrupt/incompatible caches fall back to scanning with diagnostics.
`/` continues to search only the visible listing.
The initial finder popup is retained while its backend moves to the
[shared search engine](docs/sdd/shared-search-adoption/README.md).

`i`/`I`/`a`/`A` rename the selected entry
in place (cursor at the start/end); pressing `Enter` with the name unchanged just
touches its modification time, a changed name renames it, `Escape` discards the
edit with no side effect. `o`/`O` create a new file or folder inline, positioned
immediately below/above the cursor regardless of alphabetical order; a name ending
in `/` creates a directory. Invalid names (parent traversal, nested paths, empty,
reserved, too long, or colliding) are rejected live with a status-bar message and
a recolored input, and permission failures surface only at commit time. There is
Folder navigation cancels unfinished edits and clears modal/search state. Listings
and sort/filter settings stay stable during INSERT; commit/cancel refreshes external
changes. Creation is exclusive, and touch changes the entry’s own mtime, including
symlinks. NORMAL Escape closes Quick Look first, then retains fullscreen exit.

In normal browsing, press `:` or `Ctrl+Shift+P` in either navigation profile to open
the [command palette](docs/sdd/command-palette.md). Search by title or alias,
move with arrows, Tab, Shift+Tab or Page Up/Down, and press Enter to run.
Use `:ff` for Find File, `:cd` for Jump to Directory, `:hidden` to toggle hidden
files, `:fullscreen` to toggle fullscreen, or `:q` to close the window.
Ctrl+C copies selected query text. Press Escape to dismiss before using
Ctrl+C to cancel a running file operation.

Right-click in List or Grid, or press **Shift+F10** or the **Menu** key
while browsing. The keyboard uses the selection, then the focused entry,
then the directory background. Escape or a click outside closes the menu.

- Right-click a selected entry to keep the selection, or another entry to
  target it alone. **Cut**, **Copy** and **Move to Trash** work on the whole
  set. Single entries also offer **Open**, **Copy Path**, **Rename** and,
  for supported files, **Quick Look**.
- Right-click empty space, the List header background or a Grid gap to clear
  the selection. Choose **New Folder** or **New File** and type the name
  inline. New Folder needs no trailing slash. Keyboard creation keeps its
  usual syntax. This menu also toggles hidden files, reverses name sorting
  and switches between List and Grid.
- To move items, choose **Cut**, open the destination, then choose **Paste**
  on its background. Paste always uses the displayed folder.
- In Trash, right-click an entry for **Restore**, **Restore To…** or
  **Delete Permanently**. Right-click the background for **Empty Trash**.
  Destructive actions still require confirmation.

Stage 4 ("File operations") adds asynchronous, cancellable copy/move/trash over a
single clipboard register: `yy`/`dd` (NORMAL, doubled key) yank/cut the entry under
the cursor; `y`/`d` (VISUAL, single key) act on the whole selection and return to
NORMAL; `p` pastes into the currently displayed directory (never the cursor item);
`D` (NORMAL or VISUAL) trashes with a mandatory one-key confirmation. Name
collisions pause the operation with an inline skip/overwrite/auto-rename/cancel
prompt. Auto-rename preserves literal percent sequences and uses the first free
suffix, starting with `report%1 (2).txt` for `report%1.txt`. Only the top-level
collision prompts. Nested collisions inside a
recursive copy resolve automatically as skip. `Ctrl+C` cancels the in-flight
operation from any mode, including focused editors. Escape declines trash confirmation
and leaves conflict prompts unresolved. Incomplete directory moves retain the entire
source tree; completed destination copies remain and the summary explains skipped
children and errors. Copies stage file and symlink replacements so failure or
cancellation preserves the previous destination.
Trash uses validated home or per-partition `.Trash/$uid` / `.Trash-$uid` storage,
including NFS. The summary reports validation, metadata and relocation failures.
Open **Trash** in Places to view items and restore them to their original
location or to an existing folder under a chosen name. **Restore To** uses the local folder URL
returned by the picker. Keep the suggested name to preserve the original filename
bytes, or enter a new Unicode name. **Delete Permanently**
and **Empty Trash** require confirmation and apply only to items already in Trash.
The status bar shows progress and per-item failures. See the
[Trash guide](docs/sdd/trash/README.md) for recovery behavior.
See the [release roadmap](docs/ROADMAP.md) for upcoming milestones,
[the backlog](docs/BACKLOG.md) for earlier stages and
[docs/mockups/moc1.png](docs/mockups/moc1.png) for visual direction.

The listing prioritizes filenames when space is limited, hiding Modified and then
Size columns. Each row begins with a Vim-style hybrid line-number gutter: the cursor
row shows its absolute 1-based number and every other row its distance from the cursor,
which matches count prefixes such as `5j`. The gutter is at least three digits wide,
grows with the entry count, and is always shown. The header breadcrumb lines up with the
gutter's left edge. The column-hiding widths do not yet account for the gutter, so
filenames are narrower in small windows. See the [layout verification record](docs/sdd/app-window-layout/VERIFICATION.md)
for review fixes and remaining minimum-window limitations.

Each listing row starts with a file-type icon, and the preview pane shows the same
icon (up to 128px) when no thumbnail is available. Icons come from the icon theme
Qt already selected (`QIcon::fromTheme`), matched by filename and extension, never
by reading file contents. When the theme has no match, bundled folder and generic-file
glyphs are drawn in the palette colours instead. Files never changes the icon theme
or its search paths; an icon theme installed while Files is running is picked up
after a restart. See the [icons verification record](docs/sdd/main-view-icons/VERIFICATION.md).
Folders that are Places entries (Home and the XDG user directories) show the same icon in the
listing and the preview as in the sidebar (for example `folder-documents`), falling
back to the generic folder icon when the theme lacks it. Matching is by exact listed path, so a
same-named folder elsewhere or a symlink to a place keeps the generic folder icon, and bookmarks
never change a listing icon. The list is read once at startup. See the
[named folder icons specification](docs/sdd/named-folder-icons/SPEC.md).

Entry names are also styled by type: folders render bold, symlinks render italic in the secondary
text color regardless of what they point at (a symlinked folder is styled as a symlink, not a
folder), and regular files are unchanged. See the
[entry name styling spec](docs/sdd/entry-type-name-styling/SPEC.md).

Navigation history works like Vim's jump list: `Ctrl+O` goes back and `Ctrl+I` goes forward
through previously visited folders (count prefixes such as `3 Ctrl+O` work), as do the back/forward
theme arrow buttons at the left of the header and the mouse Back/Forward buttons.
Mouse navigation takes one step and keeps focus on the listing. Returning to a folder puts the cursor back on the entry it
was on, and `h` places the cursor on the folder you just left. Revisiting a folder moves it to the
end of the history instead of discarding forward entries. History holds up to 100 folders, lives in
memory only (not kept across restarts), works in NORMAL mode only, and pauses while a prompt, Quick Look, or the finder is open.
Folders that no longer exist are skipped and dropped, with a "Skipped missing" status message.
See the [navigation history specification](docs/sdd/navigation-history/SPEC.md) and
[verification record](docs/sdd/navigation-history/VERIFICATION.md).

The footer status line starts with a pill badge naming the current mode — NORMAL, VISUAL,
SEARCH or INSERT — filled blue, violet, yellow or green respectively. It is display-only:
it takes no clicks and no keyboard focus, and it keeps a fixed width so the rest of the
status line never shifts as you change modes. Because the badge names the mode, the labels
beside it no longer repeat it: VISUAL shows just the selection count and INSERT just the
commit hint or the validation error. The badge stays visible, showing NORMAL, while a task
runs or a confirmation prompt is open. Its text contrast is verified against the default
dark scheme only. See the [mode status badge specification](docs/sdd/mode-status-badge/SPEC.md)
and [verification record](docs/sdd/mode-status-badge/VERIFICATION.md) for automated evidence
and pending native visual and accessibility acceptance.

### Configuration and remembered location

Files reads an optional `config.toml` from
`$XDG_CONFIG_HOME/holonight-files/config.toml`, or `~/.config/holonight-files/config.toml`
when `XDG_CONFIG_HOME` is unset, empty or not an absolute path. Files never creates or
changes configuration files; edit them yourself and restart to apply general settings:

```toml
[general]
restore_last_location = true   # default: false

[header]
show_close_button = false      # default: true; reloads live
```

With it enabled and no folder argument, Files reopens the last folder you had open when it
last closed normally. Only local folders are remembered: network (NFS, SMB, SSHFS, GVFS, ...)
and removable (USB, `/media`, `/run/media`) folders are skipped, and the most recent local
folder is kept instead. A folder argument always wins. If the remembered folder is gone,
not a directory, unreadable or no longer local, Files opens your home folder and the status
bar says why (for example "last location does not exist"). The location is saved to
`$XDG_STATE_HOME/holonight-files/state.toml` (default `~/.local/state/holonight-files/`)
only on a normal close and only while the setting is enabled. When several windows close,
the last one wins. A crash or kill leaves the previous state unchanged.

At startup Files splits `XDG_CURRENT_DESKTOP` on colons, ignores empty names, and
lowercases ASCII letters. It selects the first existing `config-<desktop>.toml`
in the same directory. For `HoloNight-Hyprland:HoloNight:Hyprland`, lookup is
`config-holonight-hyprland.toml`, `config-holonight.toml`, then `config-hyprland.toml`.
Only ASCII letters, digits, hyphens and underscores are accepted in names; invalid
names are diagnosed and skipped. No session identity or match means base settings only.

The selected profile overrides individual keys over `config.toml` and built-in defaults.
Omitted keys inherit; arrays replace the entire base array, including empty arrays.
Invalid values retain inherited values. A malformed or unreadable selected profile
is diagnosed and ignored without trying later candidates. Setting provenance records
default, base file or session override; Files never saves flattened effective settings.
The finder reloads the base and the selected profile when opened, retaining its last
valid policy on parse/read errors. For the finder, profile selection stays fixed for the process;
removing the selected file restores base inheritance until restart. The live header
preference reselects the first existing profile on each reload.

A missing config file means defaults with no messages. An unparseable file is ignored as a
whole with a single warning on stderr giving the path and line. A value of the wrong type
retains its inherited value (or default), and unknown keys or sections are ignored. Each of these gets its
own stderr warning. An unusable `state.toml` is also reported on stderr and treated as no
remembered location. See the [app configuration specification](docs/sdd/app-configuration/SPEC.md).

## Build and validation

See [DEVELOPMENT.md](DEVELOPMENT.md) for prerequisites, native CMake builds, explicit
provider prefixes and the shared container workflow. Use `task build`, `task test`,
`task format`, then `task check`. Installation/runtime changes require `task check:integration`.
`task visual-check` remains available for targeted rendering inspection.

`task run -- ~/Downloads` opens a folder. `--help` and `--version` remain supported;
a missing or unreadable folder falls back to home with a status message.

System installation and removal belong to the umbrella. Standalone CMake builds and
DESTDIR staging remain supported; modified owned files survive uninstall.

### Executable migration and folder handling

The supported command is `hn-files`; no `holonight-files` alias is installed.
Existing unmanaged installations must be resolved explicitly by their owner before a coordinated install.

The installed desktop entry advertises `inode/directory` and launches
`hn-files -- %f`. Files can be selected in the desktop's default file-manager
chooser; installation does not change your default. After reinstalling, use
`gio mime inode/directory` to check that `org.holonight.Files.desktop` appears.
Folder handling accepts one local folder, including spaces and Unicode, using
the existing startup fallback for invalid folders. Remote URIs and multiple
folders are outside this integration.

See [folder-handler verification](docs/sdd/folder-handler/VERIFICATION.md) for
automated evidence and pending host chooser/display acceptance.

## Architecture and ownership

Private C++ code is organized under `apps/files/{application,browsing,operations,preview,settings,state,places}`.
`DirectoryController` coordinates navigation, editing, command, preview and lifecycle sessions while preserving
its QML API. `presentation` owns Qt Quick integration; `qml` groups listing, places, inspection and status surfaces.
Each UI executable owns a HolonightFiles QML module and calls `initializeFilesEngine` before loading QML.
[Alignment specification and verification](docs/sdd/holonight-alignment/README.md) records the onboarding work.

For isolated runtime checks with verified existing provider artifacts, `scripts/prepare-runtime-check.sh`
accepts `HOLONIGHT_CONFIG_BUILD`, `HOLONIGHT_QT_BUILD`, `HOLONIGHT_IMAGES_BUILD`,
`HOLONIGHT_THUMBNAILS_BUILD` and `HOLONIGHT_SYSTEM_SERVICES_BUILD`; defaults remain `build/deps/<provider>`.
Verify provider revisions, build options and the exact Qt package versions against the runtime image first.

CI runs a separate `isolation` job for both cross-filesystem executables. It sets
`FILES_REQUIRE_FS_ISOLATION=1`, so unavailable user/mount namespaces fail the job.
Only that test invocation disables Docker seccomp and uses a namespace-permitting
AppArmor profile where AppArmor is active; it remains unprivileged and network-disabled.
Ordinary developer test runs retain optional namespace skips.
To require this coverage locally, run
`FILES_REQUIRE_FS_ISOLATION=1 ctest --preset dev -R '^files-fsops' -V`.

## Shared raster processing

Build and install `holonight-images` before configuring, using `CMAKE_PREFIX_PATH` for its prefix
(`HOLONIGHT_IMAGES_SOURCE` overrides its location). `find_package(HolonightImages CONFIG REQUIRED)`
provides `HolonightImages::Images`; custom builds pass its prefix through `CMAKE_PREFIX_PATH`.
The provider owns raster decoding and structured EXIF extraction; presentation and scheduling remain here.
See [migration SDD](docs/sdd/shared-image-architecture/DESIGN.md).
Raster outcomes retain distinct translated errors, while metadata status remains internal and quiet.
See the [shared image outcomes cycle](docs/sdd/shared-image-outcomes/SPEC.md).

Build and install `holonight-thumbnails` before configuring, using an explicit installed
checkout (`HOLONIGHT_THUMBNAILS_SOURCE` overrides its location). `find_package(HolonightThumbnails CONFIG REQUIRED)`
provides `HolonightThumbnails::Thumbnails`. Files retains source inspection, decoding and preview scheduling;
the provider owns freedesktop disk cache lookup and storage. See the
[shared thumbnail cache SDD](docs/sdd/shared-thumbnail-cache/README.md).

Image previews and thumbnails apply intrinsic EXIF orientation, including mirrors.
The pane and Quick Look show oriented full-resolution dimensions. Legacy disk
thumbnails with conflicting orientation markers regenerate lazily; see the
[image orientation cycle](docs/sdd/image-orientation/SPEC.md).

### Preview performance measurements

The opt-in [preview performance runner](docs/sdd/preview-performance/README.md) measures
cache reuse, resizing/Quick Look and selection under memory pressure in five fresh
Release processes per workload. It generates public synthetic PNG/JPEG fixtures,
validates oriented pixels, isolates caches and preserves timing, decode-attempt and
RSS evidence. See [findings and verification](docs/sdd/preview-performance/VERIFICATION.md).
These offscreen measurements do not close native sharp-preview acceptance.

The [native preview acceptance lab](docs/sdd/native-preview-acceptance/README.md)
reuses Files with passive, testing-only diagnostics and pinned photographic
fixtures. The user performs every native interaction; the runner validates
cold/disk/memory evidence without generating input. Fractional preview requests
now follow the window DPR on Wayland. The [current single-monitor candidate](docs/sdd/native-preview-acceptance/SINGLE-MONITOR.md)
tracks the four-scale manual matrix separately from [historical evidence](docs/sdd/native-preview-acceptance/VERIFICATION.md).
Physical second-monitor qualification awaits hardware and does not block this iteration.

### Comparing fresh measurement datasets

The offscreen runner also writes versioned `report.json` metadata and raw process
exit/RSS evidence. Collect baseline and candidate with the same instrumentation,
fixtures, scenarios, Release settings and installed providers. Each scenario must
have exactly five successful fresh processes. Keep output directories distinct;
the tools refuse to overwrite evidence.

```sh
python3 scripts/compare-performance.py build/measurement-baseline \
  build/measurement-candidate build/measurement-comparison
```

The comparison writes JSON and Markdown with raw-trial median/min/max, absolute
and percentage differences (`not applicable` for a zero baseline). It validates
raw XML, process exits, RSS records and evidence hashes; cached summaries are
ignored. Workload, fixture, instrumentation and rendering changes are rejected.
Checkout/build/prefix paths are normalized for compatibility and original
provenance is retained. Intentional provenance differences require one exact
`--allow FIELD=REASON` per changed field; the rejection lists the field names.
No timing gate or statistical significance is inferred. Old datasets without the
versioned contract must be recollected. See the
[maintenance SDD](docs/sdd/shared-image-maintenance/SPEC.md).

## SVG previews

Preview pane and Quick Look explicitly inspect uncompressed SVG with HoloNight Images, independently of the Qt SVG
image-reader plugin. Source reads use the verified descriptor and a 10 MiB limit. Self-contained SVGs render as
static transparent images at the viewport's requested physical pixel size, including enlargement and fractional DPR.
Document dimensions remain separate from rendered pixels and SVG skips EXIF. Default dimensions take precedence
over viewBox geometry, with positive finite viewBox fallback.

The existing PNG thumbnail tiers carry a versioned SVG rendering-policy marker, and every request validates source
resources before memory/disk cache lookup. Local linked images and other external-resource SVGs show an unsupported
preview explanation; ordinary opening in Viewer remains available. SVGZ previews are unsupported. See the
[specification](docs/sdd/shared-svg-support/SPEC.md) and [acceptance tasks](docs/sdd/shared-svg-support/TASKS.md).

## Storage devices

Storage uses the independently instantiated `HoloNightSystem::Storage` component and UDisks2 on the system bus.
Install the `udisks2` runtime package and retain an existing polkit agent for authorization prompts.
Operations are manual: no automatic mounting, encrypted-volume unlocking or disk administration is provided.
Busy devices and authorization failures are reported without forced unmounts or automatic retries.

The Devices section sits below Places, after a separator, and lists mounted fixed data volumes first,
then removable media and empty optical drives. Empty card-reader slots and unmounted internal partitions are not shown.
Each volume row shows a device icon, the name, and — once measured off the GUI thread — a used-space bar and
`345 GB free of 1 TB`, refreshed on mount changes, after file operations and every 30 s. Until then, or
while unmounted, the row shows its state instead; all volume rows are equally tall. The bar turns
violet from 90% used and to the warning colour from 95%. A drive with several visible volumes has a header.
Click the drive name or chevron, or press Enter or Space on the header, to show or hide its partitions.
The group opens on the first mount and closes after the last unmount. Files remembers your choice
between those changes until the drive disconnects.

Device icons follow the active icon theme and update when the theme or drive metadata changes.
Files uses media type and rotation rate to distinguish cards, optical drives, thumb drives, SSDs and
hard disks. A USB connection alone does not identify a thumb drive. If no suitable themed icon
renders, Files uses its bundled drive icon.

Activating a volume mounts it if needed, then opens it. Later navigation cancels that activation.
Click the eject button or press `x` once on the focused row. Holding `x` does not repeat removal.

- **Unmount partition** affects only that mounted partition, even when it is the last one.
  Unmounted partitions have no removal button.
- **Safely remove drive** on an external drive header unmounts all affected volumes, including
  hidden volumes, then powers off the drive or uses hardware eject when appropriate. The button
  works while collapsed and when nothing is mounted. Internal drives have no header removal action.
  If an unmount fails, Files stops and leaves the drive powered on.

Drives with one visible volume keep the following actions. Unmounted volumes have no button.

| Device class | How it is recognised | Removal action |
|---|---|---|
| Optical | UDisks2 `Optical` | Eject (opens the tray, also when empty) |
| External | any non-empty `ConnectionBus` | Eject when the medium leaves the drive (card slot), otherwise Safely remove (power-off); falls back to the other, then to Unmount |
| Internal | everything else | Unmount only |

Failures such as a canceled authorization appear in the status bar. Removal runs without a confirmation prompt; if the set of affected drives changes before it runs, it is
rejected and nothing is unmounted. A multi-slot card reader is only ever ejected slot by slot. If the
displayed filesystem is unmounted or removed, Files returns Home with an explanation. See the
[device actions specification](docs/sdd/device-actions/SPEC.md).

Development builds also require the sibling `holonight-system-services` repository; build its Storage component into an explicit development prefix.

Sidebar previews fade the outgoing thumbnail over 120 ms while a new selection loads,
then reserve the empty square until the existing 150 ms icon deadline. New thumbnails
appear immediately at full opacity. See the [thumbnail fade verification](docs/sdd/sidebar-thumbnail-fade/VERIFICATION.md).
Slower loads show the existing icon after 150 ms until the image arrives. Folders and completed or failed previews without images show icons
immediately. The delay is internal, with no new setting. See the
[sidebar icon delay verification](docs/sdd/sidebar-icon-delay/VERIFICATION.md).

Sidebar fallbacks stay visible across selections with the same complete icon candidate chain.
Browsing inspects selected-file metadata but does not load text. Quick Look loads supported
text on demand and discards it on close; Space during type detection opens a pinned loading
view. See [the demand-text cycle](docs/sdd/sidebar-icons-demand-text/SPEC.md).

## Finder indexing exclusions

Hidden paths are opt-in through **Include hidden**. With it enabled, `.config`, `.local/share`, `.local/state`,
and other useful dot paths remain searchable unless explicitly excluded. Normal browsing is unaffected.

The finder skips directories named `.git`, `.venv`, `.codex`, `.claude`, `.agents`, `node_modules`, `__pycache__`,
and directory names matching `build*` at any depth. It also skips the exact `~/.cache` subtree, resolved
`$XDG_CACHE_HOME` subtree (fallback `~/.cache`), and `Trash` inside resolved `$XDG_DATA_HOME`
(fallback `~/.local/share/Trash`). Duplicate exclusions are merged. Relative XDG values use the fallback.

Add optional rules to `$XDG_CONFIG_HOME/holonight-files/config.toml` (fallback
`~/.config/holonight-files/config.toml`):

```toml
[search]
exclude_paths = ["~/Downloads/large-datasets", "/mnt/archive"]
exclude_directory_patterns = ["vendor", "dist", ".pytest_cache"]
```

Rules add to built-ins; empty lists remove nothing. Paths must be absolute or start with `~/`, need not exist,
and match the named entry and its subtree at path-component boundaries. Other variable expansion is rejected.
Directory patterns match complete basenames case-sensitively: `*` matches any characters and `?` one character;
all other characters are literal, and `/` is invalid. There is no negation or reinclusion syntax. `.gitignore`
is not read.

Selecting an excluded directory or its descendant as the search root permits scanning there. Ancestor exclusions
are bypassed; exclusions still apply beneath that root. To search inside `.git`, choose it as the root.

Search settings reload whenever the finder opens; changed rules rebuild both hidden and visible index caches,
while unchanged effective rules reuse completed scans. Files reads configuration without creating or rewriting it.
Missing config means built-ins only. Invalid rules are diagnosed and ignored. Unreadable or malformed config retains
the last successfully loaded search policy (initially built-ins) and displays errors in the finder and diagnostics.
Header `show_close_button` reloads live after edits, atomic saves, creation or deletion of
the base configuration or session profiles (including `config-labwc.toml`). The first
existing profile wins even if it is invalid; invalid values inherit from the base file
or defaults. General settings retain startup loading. A Settings page is deferred to the configuration interoperability initiative.

The finder persistence benchmark can be run with
`build/dev/tests/files-finder-benchmark --persist /path/to/tree`. It uses temporary
cache/config directories and built-in exclusions, and reports cold index readiness,
traversal/persistence time, validated restore and reconstruction time, snapshot size,
query latency alongside refresh, and process resident/peak memory. Filesystem cache
warmth and tree size affect these measurements; persisted indexes still require
validation and reconstruction before results are ready.

See the [lifecycle acceptance evidence](docs/sdd/search-index-lifecycle/VERIFICATION.md) for checks and limitations.

## Installed browsing toolkit

Files consumes the independent `holonight-file-browser` repository through the installed
`HolonightFileBrowser` package (Core, Quick, Search, Storage, Preview, PreviewQuick and
Markdown). Build and install that provider before configuring Files; set `CMAKE_PREFIX_PATH`
and `QML_IMPORT_PATH` to its staged prefix during development.

Files retains `HolonightFiles`, editing/placeholder sorting, keyboard commands, operations,
watchers, navigation, settings and persistence. Shared services implement scanning, search,
devices, capacity and previews; the Files finder adapter supplies configuration reloads and
the existing `holonight-files/search/home-v1.index` cache location. The disposable snapshot
format is now version 2 and older snapshots rebuild automatically.

The provider alone installs browsing headers, libraries, CMake exports and QML modules.
See its README and `docs/sdd/shared-file-selection/DESIGN.md` for component selection and
external C++/QML consumer examples. CI pins published providers in `scripts/ci/providers.json`;
use `task check -- --siblings /path/to/umbrella` to test current sibling sources explicitly.

Drag files or folders from a listing row into another folder, another Files window, or another
application. Dragging a selected row in Visual mode transfers the whole selection. Dropping on a file or blank
listing space targets the current directory. Drops copy by default; hold Shift to move or
Ctrl to copy. Link requests (Ctrl+Shift) are unsupported. Hover near the listing's top or bottom
edge to scroll; folders do not open automatically. Existing task conflict prompts apply.
Files preserves the original filename bytes for local drops, even when two names
look identical. An invalid or unsupported URL rejects the entire drop.

The header breadcrumb frame follows the listing width during resizing, reserving space for
the view selector and close button. Its right-hand
close button uses the shared [header control](docs/header-navigation.md).

## Navigation style

Choose **Settings → Keyboard → Navigation style** to use Standard (the default) or
Vim navigation in Files, the standalone file chooser, and the Bluetooth popup. The preference
applies live, independently of Shell; text editing remains conventional. Standard
keeps arrow, Home/End, Page Up/Down and Tab navigation. Vim adds h/j/k/l, gg/G,
counts, Ctrl+U/D half pages and Ctrl+H/J/K/L panel focus where supported. In file
lists h/l go to parent/open; in grids they move horizontally. `.` toggles hidden
files; Alt+D edits the location. Text fields and modal dialogs isolate navigation.

The shared preference is in `$XDG_CONFIG_HOME/holonight/config.toml`, or
`~/.config/holonight/config.toml` when XDG_CONFIG_HOME is unset:

```toml
[input]
navigation = "vim-navigation"
```

Use `navigation = "standard"` or remove the key to restore Standard. Missing files
are never created by readers. Valid replacement/deletion applies live; invalid
updates retain the last valid setting and expose reader diagnostics. Settings Save,
Discard, reset and conflict resolution apply to this preference. Edits preserve
Shell sections, comments and unknown keys; appearance stays in its own document.

For manual migration from the unreleased `input.toml` contract, copy its `profile`
value into `[input].navigation` in `config.toml`. The old `version` and `profile`
keys are no longer read. Old files are never deleted automatically. There are no
application-specific navigation overrides.
