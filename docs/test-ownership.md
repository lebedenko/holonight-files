# Files test ownership

This audit covers provider-facing cases in Files. It changes no registrations or lane assignments. The inventory in `tests/lanes.json` governs `files-smoke`. P means portable CTest and H means the isolated host run with the real image helper. P/H means keep the exact per-case split in that inventory, including parameterized variants. A portable skip supplies no host evidence.

* **Provider implementation** tests exercise the installed library directly. They are candidates for future migration.
* **Files consumer contract** tests exercise Files policy, coordination or presentation. Keep them in Files.
* **Mixed responsibility** tests need separate assertions or cases before any migration.

## Storage and places

All cases here run in P. Storage uses HolonightFileBrowser Storage over HoloNight System Storage. Places and icons use HolonightFileBrowser Core.

| Suite or case | Classification | Contract |
| --- | --- | --- |
| StoragePolicy | Provider implementation | Device classification, removal precedence, multi-slot safety and classification icons |
| CapacityProbe | Provider implementation | Valid measurements, invalid paths and available versus reserved blocks |
| PlaceAvailabilityChecker.StatCheckerDistinguishesDirectoriesFilesAndMissingPaths | Provider implementation | Filesystem availability by entry kind and access |
| PlaceAvailabilityChecker.FakeCheckerRecordsCallingThreadAndSupportsOverrides and FakeCheckerGateBlocksUntilReleased | Files consumer contract | Files fixture records worker calls and makes recheck races reproducible |
| PlaceList and UserDirsParser | Provider implementation | Place construction and XDG parsing via forwarding headers |
| BookmarkStore, PlacesModel, PlacesWindow and SidebarNavigator | Files consumer contract | Bookmark persistence, asynchronous availability, activation, panel routing and presentation |
| IconNameResolver and IconImageProvider | Provider implementation | MIME candidates, physical sizing and theme cache behavior via forwarding headers |
| IconFallbacks and Files window icon cases | Files consumer contract | Files fallback assets and displayed rows |

The PlaceAvailabilityChecker suite has **Mixed responsibility** because the production stat checker and fixture synchronization have different owners.

### FilesStorage in devices_model_test.cpp

The suite has **Mixed responsibility**. Apply these case rules in order.

* **Files consumer contract** covers `DirectoryControllerMountNavigationAndRemovalRecoverThroughNormalNavigation` and `DevicesPanelLoadsWithPopulatedModel`. Keep controller recovery, status, Quick Look dismissal and real panel construction.
* **Mixed responsibility** covers `PowerOffRejectsChangedVolumeScopeWithoutPartialUnmount`, `PowerOffAgainstAnUnchangedScopeReachesTheDrive` and `StalePowerOffRowCannotBypassSharedScopeGuard`. Separate model dispatch from system service scope validation and backend effects. For `FiltersFixedDisksAndEmptyReadersAccordingToConsumerPolicy`, separate the model filter from the set of rows Files expects. The provider owns signal counts and error mapping in `OperationFailureIsReportedOnceForTheStatusBar` and `EveryOperationErrorReachesTheErrorLabel`. Keep the corresponding visible feedback assertion in `PlacesWindow.DeviceErrorsReachTheStatusBarNotTheSidebar` (Files consumer contract).
* **Provider implementation** covers every other case in this suite. These directly drive DevicesModel with a fake backend. They cover grouping, ordering, media visibility, mount activation and stale replies, modal guards, canonical locations, recovery signals, removal verbs, busy rows, capacity deduplication, expiry and hung probes. Keep corresponding Files panel and controller coverage even after moving model tests.

## Preview and image handling

HolonightFileBrowser Preview and PreviewQuick use HolonightImages and HolonightThumbnails. Files also integrates the Markdown component and QMarkdown.

| Suite or cases | Lane | Classification | Contract |
| --- | --- | --- | --- |
| TextPreviewService | P | Provider implementation | Binary detection, bounded reads, UTF-8 boundaries, line endings, Markdown whitespace and errors |
| ExifReader | P/H | Provider implementation | Bounded metadata parsing, fields, cancellation and malformed inputs |
| ThumbnailService, ThumbnailOrientation and ThumbnailCancellation | P/H | Provider implementation | Tier sizing, cache validation, orientation, decode and cancellation stages |
| PreviewService, ObsoleteTextRequest, PreviewThumbnailCancellation, PreviewRoundedBounds and PreviewOrientation | P/H | Provider implementation | Worker generation, progressive results, source loading, resizing and cancellation in the service |
| PreviewDecodeLimits | H | Provider implementation | Thumbnail decoding limits and typed outcomes |
| PreviewPerformance | P, opt-in | Provider implementation | Direct service cache, resize and selection pressure measurements |
| PreviewIntegration, PendingQuickLook and PreviewStress | P/H | Files consumer contract | Live selection, watch replacement, empty listing, pinned overlay and rapid paging through the controller |
| GridThumbnails | P/H | Files consumer contract | Eligibility, native paths, physical requests, fallback and presentation lifetime |
| QuickLookClassification, QuickLookPresentationTest, QuickLookPresentationLifecycle and QuickLookPresentationModel | P/H | Files consumer contract | Classification, geometry, layout, scroll, request suppression and construction |
| Files window preview cases, InspectionKeys and SidebarFallbackContinuity | P/H | Files consumer contract | Keyboard routing, rendering, focus, Markdown authorization and fallback continuity |

**PreviewConsumers** has **Mixed responsibility**. Retain the Files DPR and sidebar cases as **Files consumer contract**. In `SharedFilePreviewKeepsProgressivePixelsAndBlankSelection` separate provider FilePreview visibility from Files engine registration and service injection.

**UnknownDimensions** runs separately in `files-unknown-dimensions` under `tests/unknown-dimensions-lanes.json`. The handler proof (P), installed provider rejection (P), pre-cancellation (P), isolated codec proof (H) and isolated rejection (H) are **Provider implementation**. `PreviewRejectsAndRecoversOnValidSelection` (H) also tests **Provider implementation** directly through PreviewService. Retain equivalent user-visible error and recovery coverage in Files before migration. Preserve the synthetic known-size control and proof that the unknown-size decoder never ran.

## Search

All search cases below run in P against HolonightFileBrowser Search and HolonightSearch.

* **Files consumer contract** covers PathFinderModel and PathIndexStore. Keep model-visible matching, hidden paths, root switching, partial publication, freshness, warm-up preemption, shutdown, snapshot validation, popup loading and file versus directory acceptance.
* **SearchExclusions** has **Mixed responsibility**. `BuiltinsUserUnionBoundariesAndLiteralWildcards` and `TraversalPrunesBeforeEmissionAndAllowsExplicitRoots` are **Provider implementation**. Split `EquivalentRulesAndXdgFallbacks` into provider normalization and Files default settings. The remaining cases are **Files consumer contract** for registry validation, policy reload, cache invalidation, stale callbacks, malformed configuration, profile selection and header preferences.

The Files directory worker, proxy and controller suites also retain **Files consumer contract** coverage in P for provider roles, selection identity, directory search, history and shutdown. Keep the opt-in DirectoryPerformance rendering check and the separate files-finder-benchmark for Files browsing and index performance. The native preview observer checks the application against an explicit runtime and remains a host consumer check.

## Evidence before removal

Start any migration in a new umbrella-root session. Map every proposed removal to a provider revision, executable, case and lane with passing results for the same inputs, failure modes, synchronization and parameter sets. Require equivalent host evidence without skips wherever H applies. Preserve the consumer assertions from mixed cases and demonstrate that a broken binding or provider contract still fails in Files. Verify disjoint enumeration in both repositories, full Files acceptance and isolated runtime acceptance against the proposed installed provider before removing duplicates. No migration or pin update is authorized here.
