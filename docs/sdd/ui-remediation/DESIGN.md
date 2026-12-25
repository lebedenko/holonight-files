# HoloNight Files — UI remediation

## 1. Summary

Address the confirmed usability gaps from the December 23 review in four independently reviewable changes within `holonight-files`. Preserve the current visual identity, navigation model, three-pane layout and keyboard-first workflow.

Prepare four upstream GitHub issues for `holonight-file-browser`. No changes to `holonight-qt` appear necessary.

Upstream issue drafts are included below for submission from an umbrella-root session. No issues have been published.

## 2. Files implementation

### Milestone 1 — Listing interaction and cursor visibility

**Priority: High**

- Add a subtle, theme-aware outline to the current entry when the listing loses focus, in both List and Grid views.
- Keep keyboard focus, inactive cursor and selection visually distinct. Preserve the current selection model, gutter colors, search highlighting and inline editing behavior.
- Connect `DetailedListHeader.sortRequested("name")` to the existing filename sort-direction toggle, respecting navigation and modal guards.
- Preserve `s` keyboard sorting and consume pending Vim counts consistently.
- Correct the outdated Name header alignment comment. Keep the existing icon alignment and blank gutter header.

**Upstream dependency:** Visible sort direction and passive unsupported columns require issue FB-1. Complete their integration once the provider exposes the required API.

**Primary files:** `ListPresentation.qml`, `IconPresentation.qml`, `DirectoryController`.

### Milestone 2 — Storage sidebar usability

**Priority: High**

| Change | Implementation |
|---|---|
| Drive hierarchy | Expose the existing internal `partition` flag as a `groupedPartition` model role. Indent grouped partitions by one normal spacing token. |
| Removal clarity | Use distinct symbolic artwork for partition unmounting and whole-drive removal, with bundled fallbacks. Preserve existing tooltips and accessible names. |
| Capacity track | Improve the empty track's contrast using a suitable existing palette token or outline. Preserve current fill colors and 90%/95% thresholds. |
| Capacity captions | Show the complete caption in a tooltip whenever it is elided. Preserve the full accessible description. Adopt compact formatting after FB-2. |
| Sidebar overflow | Keep the vertical scrollbar visible whenever content exceeds the viewport. Ensure it cannot obscure removal buttons or captions. |

Preserve equal-height mounted and unmounted rows, existing collapse behavior, cursor reconciliation, removal scopes and operation policies. No changes to storage algorithms or confirmation behavior.

**Primary files:** `DevicesPanel.qml`, `SidebarPanel.qml`, `CapacityBar.qml`, `SidebarDevicesModel`.

### Milestone 3 — Visual state consistency

**Priority: Medium**

- **Selected Places icons.** Prefer available symbolic theme variants through the named `HnIcon` API and render them using the delegate's content foreground. Preserve original-color artwork when no symbolic variant exists. Tint bundled monochrome fallbacks consistently. Never apply semantic rendering directly to an `image://` source.
- **View selector.** Retain the current position and breadcrumb alignment. Add a persistent checked-state indicator and mute inactive icons. Preserve independent focus, hover, pressed and disabled states.
- **Trash separation.** Add one compact spacing token before Trash when bookmarks precede it. Keep keyboard reveal calculations synchronized with actual delegate geometry.

Use existing theme tokens throughout. Preserve the existing folder icon sizes, font weights and breadcrumb colors.

**Primary files:** `PlacesPanel.qml`, `AppHeaderBar.qml`, `SidebarPanel.qml`.

### Milestone 4 — Information presentation

**Priority: Medium**

- Replace the listing's hardcoded timestamp format with the same locale-aware short date/time convention used by the shared preview.
- Preserve stat-error messages and make complete timestamps available when elided.
- Remove obsolete local column measurements that no longer control the shared column layout, after verifying all consumers.
- Expose a read-only `visibleEntryCount` property from `DirectoryController`, derived from the listing proxy's row count.
- Display a translated, plural-aware item count in the existing reserved footer slot during NORMAL mode.

The count appears only after scanning completes, with no selection, error, task, prompt or Trash view active. Selection counts and operation feedback retain precedence. No additional filesystem enumeration is introduced.

## 3. Upstream issue drafts

Target repository: **`lebedenko/holonight-file-browser`**

### FB-1 — Feature request · High

**Title:** `DetailedListHeader: expose active sort direction and supported sortable columns`

**Problem**

`DetailedListHeader` creates interactive buttons for Name, Size and Modified and emits `sortRequested(column)`. Consumers cannot declare which columns support sorting or display the current sort direction.

HoloNight Files currently supports ascending and descending filename sorting. The shared header offers no way to communicate that state or render unsupported columns as passive labels.

**Requested behavior**

- Expose the active sort column and direction.
- Allow consumers to specify sortable columns.
- Render a theme-aware direction indicator on the active column.
- Render unsupported columns as passive labels without activation or keyboard focus.
- Preserve existing column geometry and signal semantics.

**Acceptance criteria**

- Name-only sorting is supported without misleading Size or Modified buttons.
- Keyboard-driven sort changes immediately update the indicator.
- Sort state is accessible.
- Existing consumers retain compatible defaults.

---

### FB-2 — Feature request · High

**Title:** `DevicesModel: expose compact capacity information for narrow storage sidebars`

**Problem**

The model currently exposes `capacityValid`, `capacityFraction` and a localized `capacityText` string. At the default Files sidebar width, captions such as `521 GB free of 737 GB` frequently lose the total amount through elision.

Consumers cannot reliably produce compact alternatives from a translated string.

**Requested behavior**

Expose raw available and total byte counts, or an additional localized compact capacity representation, while retaining the existing full caption.

**Acceptance criteria**

- Consumers can display both amounts compactly without parsing translated text.
- Existing capacity text remains available for accessibility and tooltips.
- Values update atomically after successful capacity refreshes.
- Existing asynchronous measurement, invalidation and refresh policies remain unchanged.

---

### FB-3 — Feature request · Medium

**Title:** `DevicesModel: provide human-readable fallback names for unlabeled volumes`

**Problem**

Unlabeled volumes can appear as raw block-device paths such as `/dev/sdb1`. These identifiers are useful for diagnostics but provide little context in a graphical file manager.

**Requested behavior**

Prefer an available filesystem label or meaningful volume name. For unlabeled volumes with known capacity, provide a localized size-based fallback such as `737 GB Volume`. Retain the original device identifier separately for tooltips and diagnostics.

**Acceptance criteria**

- Existing meaningful labels remain unchanged.
- Unlabeled volumes receive readable fallback names whenever sufficient metadata exists.
- Identically sized volumes remain distinguishable.
- Missing metadata falls back safely to the existing identifier.
- Display-name changes never affect operation targets or device identity.

---

### FB-4 — Feature request · Low

**Title:** `FilePreview: omit the Size metadata row for directories`

**Problem**

The shared preview currently displays `Size: Dir` for directories. This places a type abbreviation in a field intended to describe size.

**Requested behavior**

Identify directories through their human-readable type and omit the Size row when no meaningful size is available.

**Acceptance criteria**

- Directories are identified clearly as folders.
- Regular-file size formatting remains unchanged.
- Metadata rows collapse without leaving empty spacing.
- No directory enumeration, recursive size calculation or additional filesystem work is introduced.

This intentionally revises the previous `Dir` presentation requirement.

## 4. Verification and delivery

### Automated coverage

| Area | Required regressions |
|---|---|
| Listing | Focus transitions in List and Grid, selection membership, inline editing, search, keyboard and header sorting |
| Devices | Grouped partition indentation, correct removal artwork and dispatch, expansion, stable row heights, capacity thresholds |
| Sidebar | Overflow appearance, cursor reveal, bookmark and Trash spacing, selected symbolic and full-color icons |
| Header | Checked-state visibility, focus retention, modal guards, breadcrumb geometry |
| Metadata | Multiple locales, timestamp elision, unavailable metadata |
| Footer | Empty and populated directories, hidden-file filtering, scanning, selection, prompts and task precedence |

Register new tests in `tests/lanes.json`.

Run focused regressions first, followed by QML linting, `task build`, `task test`, formatting and `task check`. Run isolated runtime acceptance before publication.

### Manual visual acceptance

Check light and dark themes at 100%, 125%, 150% and 200% scaling, including the default 1000×700 window, short windows, narrow sidebars and expanded drive groups.

Verify inactive cursor visibility, native focus transitions, symbolic artwork, scrollbar discoverability and removal-action clarity manually.

Provider integration follows compatible upstream releases. Keep storage policies, column priorities and preview geometry unchanged.
