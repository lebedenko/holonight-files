# Finder selection history

Files records a selection after the requested directory loads or the listing
restores the exact native file under the cursor. A new navigation clears any
pending selection. The original published query is captured at acceptance.
Failed, hidden and stale entries cannot create a preference.

The state file contains at most 256 events and is limited to 1 MiB. Each
event stores the entity source, hex-encoded native path, normalized query and
timestamp. A lock and atomic save protect concurrent writers. Ranking reads
an in-memory copy and passes a per-query map to the browser. Exclusions,
hidden settings and the persistent index continue to determine eligibility.

Verify directory learning across restart, native activation, changed types,
hidden paths, scan cancellation and cache corruption. Run the Release finder
benchmark with `--persist ROOT` and `2000000`. The standalone
`tests/benchmark_indexer.py` tests demand-started watches on a temporary tree.
