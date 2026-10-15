# Glitch log

Found by testing that asks "what breaks it?". Each entry: symptom, root cause, fix, the test that guards it.

| # | Symptom | Root cause | Fix | Guard |
|---|---------|------------|-----|-------|
| 1 | Shortcuts randomly stop working until you click | Accepting an edit rebuilds Properties and deletes the focused button; with no focused widget, macOS delivers no shortcuts | Focus returns to the active viewport whenever it's lost (`QApplication::focusChanged`) | selftest §8, 12/12 runs |
| 2 | "Design ready" fired on a stale result (wrong frame, wrong weights for a moment) | Readiness compared node *counts*, so add + remove looked identical | Build revision counter: ready only when built from the latest change | selftest, audit |
| 3 | Layers could be renamed to a neighbour's name during refresh | Rows reused while signals fired, with the id updated after the text | Refresh guard flag | audit panel pass |
| 4 | Layers Delete / Move selected did nothing | Needed a highlighted row and none was set | Picks current or first layer at click time | audit panel pass |
| 5 | Panels flicker; accessibility clients (VoiceOver, `vo`) see vanished rows | Lists and combos were wiped and rebuilt on every change | In-place updates (History, Layers, Gem Library cuts, size chart, layer box) | stderr warning count |
| 6 | Picking an open line for Ring from Curve left a broken step in History | Picks didn't check that a curve was closed | Closed-only inputs reject open curves at pick time | audit |
| 7 | Boolean could use the main solid as its own tool, so nothing was left | Same object accepted twice | A pick can't reuse an object already chosen | audit |
| 8 | Commands that make nothing failed silently | No empty-output check | Graph reports *why* (no overlap, flat profile, …) | core_test --params |
| 9 | Ring size system switch broke the ring (US 7 → "EU 7") | No conversion outside Ring Rail's own panel code | Converted in Document::setParam for every node | core_test --params |
| 10 | Gem Library showed Cut before Shape | Wrong order for a designer | Shape first, cuts drawn in the chosen shape | visual |

## Known, not fixed yet
- About 175 "qt.accessibility.table … out of bounds" log lines per full audit (was 430). Qt's macOS accessibility cache lags row inserts in tree views. Invisible to users; revisit with the next Qt update.
- Scoop takes ~5–6 s on a full band; arrays of hundreds of band copies take 12–60 s (background thread, the UI stays live).
- Native file dialogs can't be driven by the audit (it uses Qt's own dialogs); the native path is verified by hand only.
