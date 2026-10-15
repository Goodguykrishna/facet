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
| 11 | A blank design showed "✓ print-ready solid" | An empty manifold reports NoError; the status bar equated watertight with print-ready | Watertight needs metal; status says "✓ watertight metal" / "no metal yet"; the tech report lists what isn't checked | core_test trust, document_test |
| 12 | Saving on a full disk said it worked and cut the design to 1 KB (3504 → 1024 bytes); the previous version was gone | Write not checked, then old file deleted before the rename | QSaveFile: unique temp file, every write checked, atomic swap; old file untouched on failure | document_test (RLIMIT_FSIZE) |
| 13 | Closing a window while it rebuilt: heap-use-after-free (AddressSanitizer, every try) | The background build used the Document's own graph and mutex | The build owns its engine and node snapshot; the Document can go at any time | document_test under ASan |
| 14 | STL / OBJ / CSV / PDF could be written from the previous geometry | Exports read the last finished result while a rebuild was pending | Exports wait for the current revision (cancellable); Document::exportStl refuses otherwise | document_test |
| 15 | A crafted .facet could hang or exhaust memory (count 1e15, NaN sizes, wrong types, mesh indices past the end, a 100 m pavé region) | File values bypassed the UI ranges; builders trusted them | sanitize() on load and paste; caps in auto pavé / milgrain; mesh data validated; file, step and layer limits | core_test, document_test |
| 16 | A 5,000-step history used ~1.25 GB of cache keys; listed newest-first it recursed 5,000 deep | Each key embedded its inputs' full keys; evaluation recursed through inputs | 128-bit digest keys; inputs evaluated first without recursion | core_test (90 ms) |
| 17 | A binary STL whose header starts with "solid" imported nothing | Format guessed from the header text | Size check first (84 + 50 × count) | document_test |
| 18 | Gem thumbnails drew the triangulation as if it were facet lines | Every triangle edge was drawn | Templates record real facet junctions; the round brilliant shows 33 + 24 = 57 facets | core_test, visual |
| 19 | Alt+H (show all) opened the Help menu on Windows / Linux | The "&Help" mnemonic took Alt+H | No mnemonic on Help | selftest "⌥H shows everything again" (failed on Linux before) |
| 20 | Clash check froze the UI; 1,504 stones took 5.4 s | Synchronous; all n² stone pairs within 30 mm intersected | Background thread + progress; box sweep for pairs; metal cut per 4 mm cell; all cores. 1.8–5× faster, same results | core_test, benchmark below |
| 21 | Gem CSV: a quote in a name broke the row; "=…" ran as a formula in Excel | No escaping | Quotes doubled, formula-leading text prefixed with ' | — |
| 22 | Undo kept a full copy of an imported mesh per step, with no limit | Whole-design JSON snapshots | Big values stored once and referenced; 500 steps | document_test |

Clash check, original vs now (4 cores): 376 loose stones 1010 → 267 ms · 1,504 loose stones 5364 → 1284 ms ·
162 / 324 seated pavé stones 3080 → 1744 / 8715 → 2443 ms · 324 unseated stones in metal 2258 → 448 ms. Same clashes found in every case.

## Known, not fixed yet
- **Fancy-shape brilliants are a warped round layout.** Facets bend out of plane: oval 8 × 6 by 53 µm, cushion 108 µm, princess 203 µm, marquise 209 µm, pear 295 µm, heart 611 µm (round: 1.3 µm). Real cuts need shape-specific facet design.
- **Brilliant defaults are steep.** Table 57 %, crown 14.5 %, depth 61.5 % give a 37.1° crown and 42.0° pavilion (shown in the Gem Library), not the 34.5° / 40.75° often quoted as ideal. Not yet checked against a cutter's reference stones.
- **Gems on Curve uses the key "rows" twice:** the stones' facet rows (detailed proportions) and the number of stone rows. With detailed proportions on, changing one changes the other.
- India, Japan and China ring sizes have no published formula; they are labelled "approx." Check against the client's gauge.
- Windows: the one POSIX-only include is now optional, but no MSVC build has been run.
- The thickness tool measures one clicked point against a fixed 0.6 mm; there is no whole-model minimum-wall check.
- About 175 "qt.accessibility.table … out of bounds" log lines per full audit (was 430). Qt's macOS accessibility cache lags row inserts in tree views. Invisible to users; revisit with the next Qt update.
- Scoop takes ~5–6 s on a full band; arrays of hundreds of band copies take 12–60 s (background thread, the UI stays live).
- Native file dialogs can't be driven by the audit (it uses Qt's own dialogs); the native path is verified by hand only.
