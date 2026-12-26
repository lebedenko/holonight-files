# M1 tasks — Context menus

[Requirements](SPEC.md) · [Design](DESIGN.md) · [Roadmap](../../ROADMAP.md)

The approved design is implemented in the Files checkout. The checkboxes
track code and automated work. Native sign-off is tracked separately below.

- [x] **T-001 — Capture and invalidate directory contexts** (REQ-F-002, REQ-F-003, REQ-F-004, REQ-F-010, REQ-C-001)
  - Extend controller and selection tests for VISUAL, MARK, a cursor outside
    the selected set, background and keyboard fallback.
  - Verify navigation, refresh, selection changes and reopening reject old
    actions even when the replacement occupies the same row or has the same label.
- [x] **T-002 — Expose typed actions and eligibility** (REQ-F-001, REQ-F-005, REQ-F-007, REQ-F-010, REQ-C-001)
  - Connect guarded dispatch to existing commands, path copying, view settings
    and register notifications. Recheck eligibility on activation.
  - Verify operation results on native filenames, repeatable copy, one-shot
    cut, paste beside a focused folder and cancellation of Move to Trash.
- [x] **T-003 — Carry creation intent through inline editing** (REQ-F-006, REQ-C-002)
  - Cover both explicit intents, keyboard suffix syntax, rename, invalid names,
    collisions, permission failures and editor cleanup.
  - Verify a plain name creates the requested type and a later keyboard
    command inherits no menu intent.
- [x] **T-004 — Build the shared menu and connect both listings** (REQ-F-001, REQ-F-002, REQ-F-003, REQ-NF-001, REQ-C-002)
  - Exercise the action tables in offscreen QML with empty and populated
    listings, scrolled rows, header background, Grid gaps and viewport edges.
  - Check grouping, unavailable actions, View checks, translated labels and
    accessible names. Verify left-click, double-click, scrolling, drag-and-drop
    and rectangle selection still reach their original handlers.
- [x] **T-005 — Connect Trash actions** (REQ-F-001, REQ-F-002, REQ-F-003, REQ-F-007, REQ-F-010)
  - Exercise both restore paths, destination cancellation, deletion and
    emptying against isolated fixtures. Check the confirmation counts.
  - Verify a refresh while choosing a destination cannot affect another entry
    and no action bypasses scanning, busy or prompt guards.
- [x] **T-006 — Integrate keyboard invocation and focus** (REQ-F-004, REQ-F-008, REQ-F-009, REQ-NF-001, REQ-C-002)
  - Exercise both invocation keys and profiles in List, Grid and Trash.
    Test all excluded input states, submenu navigation, Escape, outside click,
    window shortcuts, mouse history and a prompt arriving mid-menu.
  - Verify exactly one activation, no underlying command and correct focus
    after dismissal, view changes and transitions to editors or dialogs.
- [x] **T-007 — Document and verify M1** (all requirements)
  - Update the user guide with available actions, selection rules, invocation,
    paste destination and explicit creation. Record results below with build
    revision, environment, commands, failures and outstanding checks.
  - Verify test enumeration has no unassigned, duplicate or stale cases.
    Advance the roadmap only when the corresponding gate passes.

## Verification record

2026-12-26 · Files working tree based on `3667b65` · Linux, Qt Quick offscreen,
software rendering. Eight `ContextMenu.*` cases are registered in the portable
lane. They exercise native paths, stale tokens and refresh, VISUAL and MARK,
creation intent, rename, transfer and confirmation behavior, both listing
presentations, both profiles, prompt priority, Trash rescanning and restore.
The original seven passed with both dark and light appearance fixtures at 1×, 1.25×,
1.5×, 1.75× and 2× (70 offscreen executions). These checks
do not establish native appearance, accessibility or device behavior.

Host verification used socket access for the Unix socket fixture and host
session services for isolated previews. After the Trash fix, `task test`
passed all 24 targets in 172 seconds with the default timeout. The smoke
target reported 712 passes and seven skips (native inspection, capacity
and opt-in performance cases). Formatting and QML lint passed.

The first native review passed outside Trash. In a scrolled Trash list,
right-clicking an entry opened Empty Trash far below the pointer. The new
`ContextMenu.ScrolledTrashTargetsClickedRowAtPointer` regression reproduced
row −1 for row 13. Mapping the scene point once to list content for hit
testing and using the original scene point for the popup fixed both failures.
The new regression, Trash restore test and sidebar artwork test passed in
both appearance fixtures at all five scales. The approved explicit pointer
declaration in the artwork test resolved the prior clang-tidy finding.
The fresh pinned container passed all 24 test targets, formatting, clang-tidy,
QML lint, import policy, metadata checks and REUSE.

The pinned provider's preparation script built a fresh test bundle with the
synthetic TIFF plugin and the required AVIF and HEIF codecs, which the
current Files preparation wrapper omits. The isolated lane passed both
three-case codec selections, 122 host tests and the passive observer.

| Order | Evidence required | Status |
| --- | --- | --- |
| 1 | Focused controller, editing, file operation and offscreen QML regressions | Passed |
| 2 | Incremental native suite via `task test` | Passed, 24/24 targets |
| 3 | Fresh container acceptance via `task check` | Passed, 24/24 targets plus all quality checks |
| 4 | Isolated runtime acceptance per [CONTRIBUTING.md](../../../CONTRIBUTING.md) before publication | Passed |
| 5 | User confirmation of native checks below | Passed |

### Manual native acceptance

The user confirmed all checks outside Trash on 2026-12-26 and subsequently
confirmed that Trash worked correctly after the pointer fix.

- [x] List and Grid entry and background menus, selection and creation.
- [x] Browsing shortcuts, dismissal, focus, appearance and primary pointer workflows outside Trash.
- [x] Scroll Trash, right-click several rows and confirm the menu opens at
  the pointer with Restore, Restore To… and Delete Permanently for the
  clicked entry. Verify only blank space offers Empty Trash.
- [x] With disposable entries, verify restore and destructive confirmations
  in Trash, including cancellation.

M1 is complete. Publication and umbrella work require separate authorization.
