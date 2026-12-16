# Controller notifications and session ownership

## Intent

Keep DirectoryController as the single QML coordinator. A status update, task progress or modal change must leave the preview target alone. Watching a regular file must preserve focus. Only directory navigation emits `navigated`, including deliberate visits to the same location.

## Notification contract

| Signal | Observable values |
| --- | --- |
| locationChanged | currentPath, breadcrumbLabels, trashView, canGoUp |
| historyChanged | canGoBack, canGoForward |
| cursorChanged | cursorRow, cursorPath |
| directoryStateChanged | scanning, directoryError |
| interactionChanged | sidebarActivationEnabled, historyNavigationEnabled, transfersEnabled |
| statusMessageChanged, quickLookOpenChanged, finderOpenChanged, gridColumnsChanged, iconViewChanged | Each corresponding property |

Publish simple values at guarded writes. Compare derived groups against their last published values at the events that can change them. The small snapshot costs some storage but avoids exposing internal model churn. Recalculate history even when pruning ends without moving. Only sidebar eligibility changes reach DevicesModel. Finder remains writable from QML. Listing focus follows navigation, Quick Look dismissal and Vim mode transitions.

## Ordering and invalidation

1. On navigation, clear obsolete restore state before the synchronous listing reset. Arm the new restore after load returns. Set the breadcrumb before notifying observers.
2. On proxy changes, reconcile selection, clamp the cursor by native identity and refresh live search positions before publishing cursor changes. On directory completion, apply any pending restore and reconcile selection before publishing settled state.
3. Resolve the preview on cursor moves and proxy structure or metadata changes. A row number alone cannot identify a replacement. Watch notifications advance a revision even if the file name, size and timestamp are unchanged. Close a pinned overlay when its target disappears or changes.

## Acceptance

Run controller, editing, history, watcher, device, session persistence, shutdown and QML interaction tests followed by full native CTest. Signal spies check pruning, no-op writes, modal guards, shutdown and the absence of unrelated cursor and preview changes. Compare opt-in preview scenarios on the same runtime. Native Wayland rendering and focus require operator verification.

## Session boundaries

DirectoryController owns four ordinary C++ objects in dependency order. The other sessions receive NavigationSession by reference and use its public operations. No session grants production friendship. NavigationSession alone can call private controller coordination methods for navigation reset, invalidation and publication. The test access struct can still supply deterministic workers and inspect history.

* NavigationSession owns the model, proxy, breadcrumbs, history, restore guards and watcher. It resolves the current source index, restores a persistent source across presentation changes and replaces the single watched file. An empty target detaches the old watch.
* EditingSession owns the active placeholder, insert cleanup, pre-search identity and listing revisions. Navigation resets editing without starting a refresh of the outgoing directory.
* PreviewSelection owns the selected path, invalidation revision and Quick Look transitions. It updates the service before announcing an overlay change. The coordinator updates interaction eligibility on that signal.
* SessionLifecycle records accepted local loads and captures all pending workers before requesting shutdown. It persists the last location once after all workers finish. The controller publishes resulting directory and interaction changes.

Check the generated QML type metadata against the notification revision. Run the same acceptance suite with particular attention to invalid selections, placeholder removal, pending restores, device recovery and duplicate worker completion.
