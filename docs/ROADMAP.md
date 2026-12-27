# HoloNight Files release roadmap

This roadmap sets the order and status of upcoming work. The [backlog](BACKLOG.md)
preserves earlier implementation and acceptance records.

| Milestone | Deliverable | Status |
|---|---|---|
| **M1** | Context menus | Complete |
| **M2** | Bookmark management | Awaiting acceptance |
| **M3** | PDF Quick Look | Planned |
| **M4** | Responsive layout hardening | Planned |
| **M5** | Video and audio previews | Planned |
| **M6** | Graphical settings | Planned |
| **M7** | Release readiness | Planned |

Each milestone gets its own design and acceptance cycle. Move from **Planned** to **In progress** when implementation begins, then to
**Awaiting acceptance** when automated checks pass. Mark **Complete** only
after all acceptance gates pass.

## M1 — Context menus

List, Grid and Trash now expose existing actions through right-click,
Shift+F10 and the Menu key. Automated checks passed, and the user confirmed
native behavior after rechecking the Trash fix.

See the [requirements](sdd/context-menus/SPEC.md),
[design](sdd/context-menus/DESIGN.md) and
[acceptance record](sdd/context-menus/TASKS.md#verification-record).

M3–M6 receive separate designs in their own planning cycles.

## M2 — Bookmark management

See the [design and acceptance checks](sdd/bookmark-management/DESIGN.md).

- Add, rename, edit, remove and reorder bookmarks.
- Integrate bookmark actions into the sidebar and context menus.
- Support external edits to `places.toml`, atomic saves and conflict resolution through shared configuration infrastructure.
- Preserve existing bookmarks, XDG places and configuration compatibility.

## M3 — PDF Quick Look

- Render PDF documents inside Quick Look.
- Provide page navigation, scrolling and zoom.
- Handle large, malformed and password-protected documents gracefully.
- Evaluate shared preview infrastructure before introducing dependencies.

## M4 — Responsive layout hardening

- Resolve minimum-window sidebar, listing and preview conflicts.
- Account for the line-number gutter when hiding columns.
- Verify narrow windows, long filenames, different font sizes and fractional scaling.
- Preserve usability across List and Grid views.

## M5 — Video and audio previews

- Support media previews through Quick Look.
- Provide playback, seeking, volume and basic metadata.
- Handle unsupported formats and playback failures gracefully.
- Release playback resources when previews close or change.

## M6 — Graphical settings

- Reuse shared HoloNight configuration infrastructure and applicable Shell settings components.
- Support Save, Discard, Reset and conflict resolution.
- Preserve comments, unrelated settings and session-specific overrides.
- Support simultaneous graphical and text-editor changes without silent data loss.
- Coordinate shared component work from the umbrella repository.

Deterministic mount-point selection remains a separate, low-priority shared-provider follow-up.

## M7 — Release readiness

M7 follows a strict sequence. Release-wide automation and profiling begin after user-facing functionality has been accepted. Routine regression testing remains part of every earlier milestone and bug fix.

### M7.1 — User-facing bug resolution

- Collect known issues directly from the user's experience.
- Maintain a numbered issue register with reproduction steps, expected behavior, actual behavior, severity, status and verification evidence.
- Reproduce and fix each confirmed issue with focused regression coverage.
- Repeat manual verification with the user.
- Include newly discovered functional issues in the same register.

**Exit gate** — The user confirms that no known user-facing functional issues remain.

### M7.2 — Automated verification and quality

- Review existing coverage and identify missing regression scenarios.
- Complete outstanding filesystem, Trash, multi-filesystem and failure-recovery acceptance cases.
- Run functional, integration, accessibility, sanitizer, static analysis and packaging checks.
- Verify installed and isolated runtime behavior.
- Reopen M7.1 if a user-facing functional defect is discovered.

### M7.3 — Performance profiling

Establish reproducible release-build measurements for the following workflows.

- Cold and warm startup.
- Small and large directory loading.
- Scrolling, selection and Grid rendering.
- Search indexing and query latency.
- Thumbnail generation, cache reuse and Quick Look.
- File operations, cancellation and progress updates.
- CPU consumption, memory growth, disk I/O and UI responsiveness.

Record hardware, build configuration, datasets, measurement methodology and baseline results.

### M7.4 — Performance triage

Every discovered performance issue receives a measured impact, reproduction case, severity and explicit release decision.

| Severity | User impact |
|---|---|
| P0 — Critical | Unusable workflows, hangs or resource exhaustion |
| P1 — High | Significant delays or repeated disruption of common workflows |
| P2 — Medium | Noticeable degradation with usable workarounds |
| P3 — Low | Minor inefficiencies or uncommon scenarios |

Each issue requires one of two agreed dispositions.

- **Current release** — fix, repeat the benchmark and verify regressions.
- **Next release** — document the rationale, measured impact and follow-up milestone.

Review dispositions with the user. No performance finding is silently deferred or left unclassified.

### M7.5 — Final release acceptance

- Re-run affected checks after fixes.
- Verify packaging, desktop integration and installed application behavior.
- Confirm that all current-release issues are resolved.
- Confirm that all deferred performance findings are documented.
- Obtain final user acceptance.

Publication, coordinated installation and umbrella pin changes require separate authorization.
