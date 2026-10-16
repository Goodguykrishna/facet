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
| 23 | Crash-recovery autosave never ran on its timer (only explicit writes worked) | The timer was connected to a lambda with `Qt::UniqueConnection`, which Qt refuses at run time with only a log warning | Connected once in the constructor. Automated runs (self-test, smoke, audit) now fail on any connection Qt refuses | document_test: the child process now crashes after the *timer* autosaved (old code: 8 failures); `countRefused` in main.cpp |
| 24 | Production check failed every template on "thin walls" that were notch sides, seat rims and hole edges | Thin places told apart by patch area only; any acute edge reads close to 0 mm at its tip | A thin wall is a far side within 30° of parallel over ≥ 0.25 mm²; where surfaces meet at an angle it is an edge to review | core_test: 60° prism → edges; 0.4 mm fin on a block → wall |
| 25 | Seat holes left 0.14 mm walls beside the hole in a 3.4 mm bar; in narrow shanks the hole grazed the sides | Hole radius fixed at 0.42 × girdle radius | Hole sized from the metal around it: a 0.6 mm wall beside it, or through the side at 45° or more | core_test: 6 mm stone in 6 / 3.4 / 2.4 / 1.9 mm bars (old code fails at 3.4) |
| 26 | Self-test screenshots were never written | The output folder wasn't created | Created by the self-test | CI artifact `selftest-*` |
| 27 | Eternity template: 0.17 mm metal beside every stone | Stones buried with their tables just under the top of a band only 0.4 mm wider than them | Shared-prong layout: 2.2 × 1.7 mm band, girdles 0.2 mm above it, 0.8 mm shared prongs | Production check: no thin walls (edges at prong notches to review) |
| 28 | Tech report cut off at the bottom of page 1 | One page, no page breaks | Runs over as many pages as needed | Audit renders it; checked by eye |
| 29 | Stud template: the post fell off the basket (two pieces) | The post started inside the stone, so the stone's seat hole drilled through the 0.9 mm post | A post behind a stone starts 0.4 mm clear of the culet; no hole where the culet is clear of metal; a hole never cuts through metal narrow all round (a post, a wire) | core_test: every template is one piece |
| 30 | Basket prongs grazed the pavilion, leaving long knife-thin lips | Prongs converging under the stone ran inside the pavilion, and the setting's own stone cut carried a wide culet cone | Below the bearing notch prongs keep 0.05 mm outside the pavilion; a setting's cut is the stone itself (the wide cone is for seats in other metal) | core_test templates |
| 31 | Bezel wall 0.4 mm at the girdle (set to 0.6), slivers over steep crowns | The base taper started at the top edge; the window left a ledge over the crown; the clearance scale used the short radius | Straight wall around the girdle and seat, taper below; window down to the crown; clearance from the longest radius; a lip over the crown only where it can be ≥ 0.6 mm | core_test templates; pear pendant passes |
| 32 | Tennis bracelet: two loose loops held together only by the stones | Rails ran along each side with nothing joining them | With rails on, a bar under each stone joins the sides (where it clears the culet) | core_test: one piece |
| 33 | Stud, Cluster, Tennis templates: prongs 0.6–0.75 mm, under the cast minimum | Template values | 0.8 mm (Stud: the head's 1.0 / 0.9 defaults); Cluster petals 0.2 mm further out so prongs don't crowd | core_test: templates pass |

Clash check, original vs now (4 cores): 376 loose stones 1010 → 267 ms · 1,504 loose stones 5364 → 1284 ms ·
162 / 324 seated pavé stones 3080 → 1744 / 8715 → 2443 ms · 324 unseated stones in metal 2258 → 448 ms. Same clashes found in every case.

## Known, not fixed yet
- **Fancy-shape brilliants are a warped round layout.** Facets bend out of plane: oval 8 × 6 by 53 µm, cushion 108 µm, princess 203 µm, marquise 209 µm, pear 295 µm, heart 611 µm (round: 1.3 µm). Real cuts need shape-specific facet design.
- **Brilliant defaults are steep.** Table 57 %, crown 14.5 %, depth 61.5 % give a 37.1° crown and 42.0° pavilion (shown in the Gem Library), not the 34.5° / 40.75° often quoted as ideal. Not yet checked against a cutter's reference stones.
- India, Japan and China ring sizes have no published formula; they are labelled "approx." Check against the client's gauge.
- **Halo template fails the production check** (default cast-gold limits): 0.55 mm shared prongs on 1.1 mm stones, and 0.1 mm webs where both neighbouring seats cut a prong between stones 0.12 mm apart. Needs a jeweller's decision on micro-pavé: are beads under ~2 mm stones judged by the bead or the prong minimum, how close may stones sit, and should seats be pre-cut into shared prongs at all. Every other template passes (edges to review only).
- Narrow gaps between metal surfaces (investment that can break off in casting) are not checked.
- About 175 "qt.accessibility.table … out of bounds" log lines per full audit (was 430). Qt's macOS accessibility cache lags row inserts in tree views. Invisible to users; revisit with the next Qt update.
- Scoop takes ~5–6 s on a full band; arrays of hundreds of band copies take 12–60 s (background thread, the UI stays live).
- Native file dialogs can't be driven by the audit (it uses Qt's own dialogs); the native path is verified by hand only.
