# Facet requirements matrix

The single place that says what Facet must do, what it does today, and what evidence backs each status.
Updated with every milestone. A requirement is **Done** only when it is implemented, tested, and verified on
each platform it names. Writing the code, a passing unit test, or a Linux-only build is not enough.

**Status:** Done · Partial (what exists and what's missing is stated) · Open · **Needs external evidence**
(this environment can't produce it; the exact evidence needed is listed).

**Platforms:** L = Linux (developer build here; not a shipped platform) · M = macOS · W = Windows. Results: ✓ verified, ✗ failing,
– not run. macOS and Windows results come from CI runners (`.github/workflows/ci.yml`) unless marked "device".

Last updated: 2026-10-20.

---

## F. Foundation: data safety and security

| ID | Requirement and acceptance criteria | Status | Code | Tests / checks | L | M | W | Risks / limits |
|----|------|------|------|------|---|---|---|------|
| F1 | **Save never loses the previous file.** A failed write (full disk, crash, failed swap) leaves the old file intact and reports the error. No fixed temp name; symlinks not followed. | Done | `Document::save` (QSaveFile) | document_test: save/reopen (L/M/W); full disk via RLIMIT_FSIZE and planted symlink (Linux only: `__unix__`) | ✓ | ✓ | ✓ | Full-disk case not simulated on macOS/Windows |
| F2 | **Crash recovery.** Unsaved work survives a crash or power loss: periodic autosave to a recovery file, offered on next launch, removed after a normal save/close. | Partial | `Document::enableRecovery/writeRecovery/openRecovery`, launch prompt in `main.cpp` | document_test: child process edits, the 60 s timer (100 ms in the test) autosaves, process aborts; orphan found, reopened, removed; discard on close | ✓ | ✓ | ✓ | The launch prompt (Recover / Not Now / Delete) is skipped in automated runs: not yet exercised by a test |
| F3 | **Untrusted project files can't hang, crash or exhaust the app**, on every input path (open, paste, StyleSheets): size, step count, ids, layers, types, NaN, counts, embedded mesh, point lists, text. A refused file leaves the open design untouched. | Done | `Document::fromJson/open`, `facet::sanitize`, limits in `graph.h`, builder checks | core_test + document_test hostile/boundary cases | ✓ | ✓ | ✓ | No fuzzing campaign yet (F9) |
| F4 | **Imported meshes are validated and bounded** (STL binary/ASCII, OBJ): size, triangle count, NaN, bad indices; same limit for meshes embedded in projects. | Done | `Document::meshData`, `importedMesh` builder | document_test import cases; core_test embedded limit; smoke re-imports its own STL | ✓ | ✓ | ✓ | |
| F5 | **Exports match the design on screen**: STL/OBJ/CSV/PDF wait for the current rebuild or refuse; partial files never written. | Done | `MainWindow::waitForCurrentResult`, `Document::exportStl` | document_test export guard | ✓ | ✓ | ✓ | |
| F6 | **Closing a design mid-rebuild is safe.** | Done | `Document` engine ownership | document_test (L/M/W); under ASan on Linux (original code: use-after-free) | ✓ | ✓ | ✓ | Sanitizers run on Linux only |
| F7 | **Undo/redo is exact and bounded.** Restores exactly; no in-band markers; big values stored once and freed when unused; 500 steps. | Done | `Document::Snapshot` | document_test marker text, 4.5 MB mesh freed | ✓ | ✓ | ✓ | |
| F8 | **Old files keep opening with the same result** (format migrations tested). | Partial | `facet::upgrade` | Gems on Curve rows migration tested | ✓ | – | – | Only one migration so far; no corpus of old files |
| F9 | **Fuzzed file inputs**: random/mutated .facet, STL, OBJ for N minutes without crash or hang (sanitizers on). | Open | — | — | – | – | – | |
| F10 | **Every builder option is safe**: each builder, every option at min/max/each choice, builds or reports why, within a memory and time budget. | Done (Linux) | `core_test --params`, `tooManyCopies`, per-step limits | Sweep: 60 builders, 1364 evaluations, 24 explained refusals, peak 621 MB (original: OOM at ~14 GB), slowest 8.4 s (halo) | ✓ | – | – | Sweep takes 12 min; not run on macOS/Windows CI. Halo options take 4–8 s (Q items) |
| F11 | **Legacy Electron prototype** not exploitable if kept: path boundary, navigation, IPC sender, dependency advisories. | Partial | `legacy/electron/main.cjs` | Node guard review; `npm audit` reports 8 moderate findings, none high/critical | – | – | – | Not in the native CI release path; npm's suggested package fix needs review; decide to retire or maintain `legacy/` |
| F12 | **Release dependencies stay security-patched and traceable.** | Partial | `.github/workflows/ci.yml` | Qt CI pin moved from 6.8.3 to 6.8.9; YAML checked locally | – | pending | pending | Updated CI has not run yet; Actions use movable major tags, Manifold uses a tag, and no SBOM is generated |

## W. Professional CAD and jewelry workflows

| ID | Requirement and acceptance criteria | Status | Code | Tests / checks | L | M | W | Risks / limits |
|----|------|------|------|------|---|---|---|------|
| W1 | **Parametric history**: every step editable later; edits propagate downstream; Enter/Esc; F5 re-edit. | Done (Linux) | `graph.cpp`, `Document` edit session | selftest, core_test Quick Start replay | ✓ | – | – | |
| W2 | **Exact dimensional input**: typed values for every parameter and transform; drawing by typed coordinates / lengths. | Partial | ScrubField, command line, gumball fields | selftest "size 9", G X 2 | ✓ | – | – | Drawing tools take clicks only; no typed coordinates while drawing |
| W3 | **Ring construction**: sizes in all common systems, rail, profiles, sweep, signet, scoop, outside rail. | Partial | `builders_ring.cpp` | core_test | ✓ | – | – | No split shank, cathedral shoulders, bypass, comfort-fit control, profile variation along the shank beyond placed profiles |
| W4 | **Stone placement**: single, on curve (taper, rows), on surface, between curves, halo, auto pavé, offset curves. | Done (Linux) | `builders_gems.cpp`, `builders_model.cpp` | core_test, sweep | ✓ | – | – | Needs designer review (R2) |
| W5 | **Settings**: heads/prongs, shared prongs, bezel, pearl cup, pavé beads, channel and gem cutters, seats cut automatically. | Partial | `builders_settings.cpp`, `builders_model.cpp` | core_test clash = 0 | ✓ | – | – | No bar, tension, gypsy/flush-specific, U-cut/cathedral galleries, per-prong editing |
| W6 | **Curves and solids**: draw, offset, curve on object, extrude, revolve, loft, pipe, sweep, booleans, primitives, text. | Partial | `builders_curves.cpp`, `builders_solids.cpp` | sweep, audit | ✓ | – | – | No fillet/chamfer, shell, curve control-point editing in the viewport, sub-d/freeform |
| W7 | **Transforms**: move/rotate/scale, mirror, arrays, bend/twist/taper/flow, gumball. | Done (Linux) | `builders_transform.cpp` | selftest gumball, G X 2 | ✓ | – | – | |
| W8 | **Findings**: bail, jump ring, post, chain. | Partial | `builders_findings.cpp` | sweep | ✓ | – | – | No clasps, lever-backs, butterflies, hinges |
| W9 | **Measurement and inspection**: distance, wall thickness at a point (of the printed metal, against the process minimum), clash check, weights by alloy, gem report. | Done (Linux) | `analysis.cpp`, Viewport tools | core_test clash; selftest thickness tool reads the band (1.80 mm) and warns against the set minimum | ✓ | ✓ | ✓ |  |
| W10 | **Selection of sub-elements** (individual prong, face, edge) for editing. | Open | — | — | – | – | – | Selection resolves to a whole step |
| W11 | **Save / reopen fidelity**: reopen gives the identical design and geometry. | Partial | `Document` | document_test save→reopen same stones | ✓ | – | – | No full template round-trip test of geometry yet |

## G. Gemstone geometry

| ID | Requirement and acceptance criteria | Status | Code | Tests / checks | L | M | W | Risks / limits |
|----|------|------|------|------|---|---|---|------|
| G1 | **Round brilliant**: 57 planar facets; stated angles match the mesh. | Done (Linux) | `gems.cpp makeFaceted` | core_test 33+24 facets, angles from mesh | ✓ | – | – | |
| G2 | **Brilliant default proportions reviewed by a gem cutter** (today 37.1° crown / 42.0° pavilion). | **Needs external evidence** | `cutStyles()` | — | – | – | – | Changing defaults changes weights of existing designs; needs cutter sign-off + migration |
| G3 | **Fancy shapes have their own planar facet designs** (oval, pear, marquise, heart, cushion, princess, radiant, emerald/asscher step, trillion…): every facet planar to ≤ 5 µm, facet counts per published layout, symmetric. | Open | — | Measured today: oval 53 µm, princess 203 µm, pear 295 µm, heart 611 µm off-plane | – | – | – | Current fancy brilliants are warped round layouts |
| G4 | **Per-shape regression fixtures**: facet count, planarity, symmetry, L/W, depth, table, crown/pavilion angles, carat for reference sizes. | Open | — | — | – | – | – | |
| G5 | **Gem-cutter review of every supported cut** against reference stones. | **Needs external evidence** | — | — | – | – | – | |
| G6 | **Thumbnails show real facet lines.** | Done (Linux) | `Icons.cpp gemThumb` | visual + facet edges test | ✓ | – | – | |

## P. Production checks

| ID | Requirement and acceptance criteria | Status | Code | Tests / checks | L | M | W | Risks / limits |
|----|------|------|------|------|---|---|---|------|
| P1 | **Whole-model minimum wall thickness** with configurable limit per process (cast / resin / direct metal); report thinnest spots; view them. | Partial | `wallThickness`, `productionCheck`, `ProductionPanel`, `Viewport::setMarkers` | core_test: 0.5 mm plate reads 0.496, 4 mm sphere 3.97, 2 mm block passes; 60° prism = edges, 0.4 mm fin = wall; every template but Halo passes; selftest (L, and CI run 7 on macOS / Windows): findings marked in the views | ✓ | ✓ | ✓ | Sampled (≈60 samples/mm²), not exhaustive; 0.01 mm measuring tolerance. Limits are bench starting points, not certified (R3). Halo template fails pending a micro-pavé decision (R1/R2). |
| P2 | **Prong checks**: diameter ≥ limit, height over girdle, coverage. | Partial | `productionCheck` | core_test: 0.5 mm prongs fail | ✓ | – | – | Diameter only (heads, prong placers, halos, prongs on surface; pavé beads). Height over the girdle and coverage of the stone are not checked |
| P3 | **Stone seat and clearance**: each stone seated (seat cut present), no stone–metal or stone–stone collision, minimum gap between stones. | Partial | `findClashes`, `productionCheck` | core_test: stone 8 mm above the metal not held; stones 0.05 mm apart flagged; overlap; seat holes in 6/3.4/2.4/1.9 mm bars leave no thin wall | ✓ | – | – | Seat depth and bearing fit to real stones are not checked (listed in the report). Pending CI on macOS/Windows |
| P4 | **Export gate**: one checklist (pass / warn / fail) before STL export and in the tech report: non-empty, watertight, no failed steps, P1–P3 results, plus the list of conditions Facet can't verify. Never "print-ready" from watertightness alone. | Partial | `MainWindow::exportStl` (STL for Printing), `techReport`, status bar | selftest: Production Check panel, markers, out-of-date on edit and on limit change; audit presses the commands | ✓ | ✓ | ✓ | The export dialog itself is driven only by the audit (no assertion on its text). |
| P5 | **Shrinkage compensation** per alloy/process on export. | Partial | `ProductionRules::shrinkage`, `Document::exportStl(scale)` | document_test: a 2 % export is 2 % larger; absurd scales refused | ✓ | – | – | A % set by the user is applied to STL for Printing; no per-alloy defaults (0 % unless set, since casters often compensate themselves) |

## U. User interface

| ID | Requirement and acceptance criteria | Status | Code | Tests / checks | L | M | W | Risks / limits |
|----|------|------|------|------|---|---|---|------|
| U1 | **Viewport-first default**: the main viewport takes 70–80 % of the window area at the default size. | Done (Linux, macOS) | `Areas.cpp`, `MainWindow::applyWorkspace` (Model), `Ribbon::setFolded` | selftest measures the main view: 71.1 % of a 1440×900 window (Linux 1152×800 px), 77.1 % of 1920×1080; it fails if the window could not be given that size, and then prints where the space went. Earlier, with a 270 px panel column: 70.3 % (macOS CI 1132×805 px), which fell to 69.9 % on Linux when new system fonts were installed, and Windows CI measured 64.1 % (the window's real size unknown: now printed). Before areas: one of four views ≈ 22 %, all four together ≈ 56 % of the width | ✓ | pending | ✗ (run 9) | Measured with the ribbon folded, its default on screens under 1200 px tall (a tab opens its commands as a drop-down; pin it open with ▴ or Ctrl+F1). |
| U2 | **Areas**: split, join, swap, maximize; choose each area's editor (3D view, history, properties, layers, gems, report). | Partial | `Areas.h/.cpp` (`AreaHost`, `ViewArea`) | selftest: split side by side and top/bottom (new view keeps snap, gumball, tool), maximise shows one, join closes; audit presses every area command | ✓ | ✓ | – | Areas hold 3D views (Top / Front / Right / Perspective). Panels (history, properties, layers, gems, reports) are dock panels: they move, tab, float and close, but are not area editors. No swap-by-drag |
| U3 | **Workspaces**: named layouts for jewelry tasks (Model, Stones & Settings, Production, Presentation), switchable, user-editable. | Done (Linux, macOS) | `MainWindow::applyWorkspace/storeWorkspace/defaultDocks` | selftest: Model (one view), Stones (gem library), Production (check panel + Perspective / Top), Four Views (2×2); screenshots of each | ✓ | ✓ | – | Model · Stones · Production · Four Views, plus any saved with Save Workspace As. No Presentation (render) workspace yet: Facet has no render mode beyond the viewport shading |
| U4 | **Layouts persist** across sessions; reset to default available. | Done (Linux, macOS) | `storeWorkspace` (on switching away and on close), `resetWorkspace` | selftest: a new window opens with the Model layout as it was left; Reset Workspace restores one view | ✓ | ✓ | – | Stored per user in the app settings (views, panels and their sizes, ribbon fold, ribbon tab) |
| U5 | **Tool feedback**: active tool and next step shown in the viewport/status; keyboard hints; consistent controls. | Partial | prompt bar, status keys | selftest | ✓ | – | – | |
| U6 | **Discoverability**: command search, menus, context menus. | Done (Linux) | Ribbon search, menus, pies | audit 118 commands | ✓ | – | – | |
| U7 | **Every command and button works** (audit) on each platform. | Partial | `runAudit` | 133 commands + 31 panel buttons, 0 problems on macOS (2026-10-20); detector now observes tooltips and fold bodies | ✓ | ✓ | – | Command state changes are checked; designer task usability is not established by this audit |
| U8 | **Visual style**: palette proposed for user review, not chosen unilaterally. | **Needs user decision** | proposal: three palettes (A Graphite = today's colours refined, B Slate, C Studio light) shown on the new layout, every text pairing ≥ 4.5:1, logo gold unchanged | contrast computed per pairing | – | – | – | Nothing applied. Waiting for the user's choice |

## X. Exchange and exact geometry

| ID | Requirement and acceptance criteria | Status | Code | Tests / checks | L | M | W | Risks / limits |
|----|------|------|------|------|---|---|---|------|
| X1 | **STL / OBJ export and import** round-trip within tolerance. | Partial | `Document::exportStl/meshData`, `MainWindow::exportObj` | import tests | ✓ | – | – | No export→import round-trip test |
| X2 | **3MF export** (units, multiple objects, materials) readable by slicers; **3MF import**. | **Done (Linux)**; macOS / Windows: CI pending | `core/exchange.cpp` (`write3mf`, `read3mf`, vendored miniz 3.0.2); `Document::export3mf/meshData3mf`; File ▸ 3MF for Printing (production gate and shrinkage, as STL) / 3MF with Stones / Import | core_test: round trip, units, transforms, zip bomb, hostile XML, 5 packages written by lib3mf (rotation, inches, components, mirror, µm); document_test: volume after re-import, shrinkage, stale and empty refused; smoke; CI: lib3mf 2.5.0 strict mode on each OS. By hand on Linux: PrusaSlicer 2.7.2 reads Facet's 3MF (manifold, same 214.1833 mm³ volume, no repairs) and slices it for FDM and SLA; Facet reads PrusaSlicer's 3MF (rotated, placed on the bed) at the same volume | ✓ | pending | pending | Import reads the core specification only: multi-file packages (Production extension, e.g. Bambu Studio projects) are refused with a message. Not tried in Cura, Bambu Studio, Chitubox or Formlabs PreForm. Two-tone metal is one object named "Mixed metals" (it prints as one solid) |
| X3 | **3DM (Rhino) exchange**: export meshes (and later NURBS) readable by Rhino/MatrixGold; import 3DM meshes. | Open | — | — | – | – | – | Needs openNURBS; Rhino-side verification needs a Rhino user |
| X4 | **STEP / IGES exchange** for CAM and suppliers. | Open | — | — | – | – | – | Faceted STEP possible via OCCT; exact B-rep needs a NURBS kernel (X5) |
| X5 | **Exact (NURBS / B-rep) geometry** for precise surfaces. | Open | — | — | – | – | – | Architectural: Facet is mesh-based (Manifold). No claim of exact CAD until implemented |

## Q. Performance

| ID | Requirement and acceptance criteria | Status | Code | Tests / checks | L | M | W | Risks / limits |
|----|------|------|------|------|---|---|---|------|
| Q1 | **Targets defined first** for small / medium / large designs: open, save, rebuild p50/p95, memory, viewport frame time p50/p95, with 1, 5, 20 open designs. | Done | `PERFORMANCE.md` | Targets set before measurement; MacBook Air M4 results in `AUDIT-2026-10-20.md` | ✓ | ✓ | – | Only one real Mac tested so far |
| Q2 | **Benchmark harness** produces those numbers reproducibly. | Done | `src/app/Perf.cpp` (`--perf`) | MacBook Air M4 run wrote `perf.json`; four target misses | ✓ | ✓ | – | CI and real Windows hardware runs remain outstanding |
| Q3 | **Measured on defined Mac and Windows hardware.** | Partial | `src/app/Perf.cpp` | MacBook Air M4, 16 GB, Metal; results in `AUDIT-2026-10-20.md` | – | ✓ | – | No real Windows GPU laptop or Intel Mac tested |
| Q4 | **Clash check** fast on dense pavé. | Done (Linux) | `findClashes` | benchmark 1.8–5× vs original | ✓ | – | – | |

## D. Delivery

| ID | Requirement and acceptance criteria | Status | Code | Tests / checks | L | M | W | Risks / limits |
|----|------|------|------|------|---|---|---|------|
| D1 | **Builds and tests pass on macOS and Windows** (core, document, UI self-test). | Done | `.github/workflows/ci.yml` | CI run 6 (`b0ce990`): build, core, document, UI self-test, smoke pass on ubuntu-24.04, macos-14 (universal), windows-2022 (MSVC) | ✓ | ✓ | ✓ | CI VMs, not real user machines |
| D2 | **Installers**: macOS DMG with the app; Windows installer; both bundle Qt and dependencies. | Done (unsigned) | CPack DragNDrop / NSIS, `qt_generate_deploy_app_script` | CI run 6: `Facet-0.6.0-macOS.dmg` (arm64 + x86_64), `Facet-0.6.0-Windows-x64.exe` | – | ✓ | ✓ | Unsigned: see D5 |
| D3 | **Clean-machine install**: install, launch, open/save a design, export, uninstall, on a machine without Qt or dev tools. | Partial | `install-test` job | CI run 6 on fresh runners without Qt: macOS signature (ad-hoc) verified, both architectures, no links outside the bundle, smoke ×2, UI self-test, removal; Windows silent install, smoke ×2, UI self-test, uninstall | – | ✓ | ✓ | Runners still have Xcode / Visual Studio installed: a consumer machine without them is not yet verified (R2) |
| D4 | **.facet file association** (double-click opens Facet) on both platforms. | Partial | `cmake/Info.plist.in` (UTI `in.facet.design`), NSIS HKCR, `FileOpenFilter` | CI: Launch Services resolves a .facet to Facet.app; HKCR `.facet → Facet.Design`, open command verified and run (`Facet.exe "file"` opens it) | – | ✓ | ✓ | A real double-click (Finder's open event) is not exercised in CI |
| D5 | **Signing**: macOS Developer ID signature + notarization; Windows Authenticode. | **Needs external evidence** | `tools/package-mac.sh` (ad-hoc) | — | – | – | – | Needs Apple Developer account and a Windows code-signing certificate |
| D6 | **Updates / uninstall** behave cleanly (reinstall over, uninstall leaves no files except user data). | Partial | NSIS uninstaller | CI now repeats a same-version silent install and verifies the executable and association; updated CI has not run yet | – | ✓ | pending | Older-version upgrade and a real interactive install remain unverified; no update mechanism |

## R. Domain review and user testing

| ID | Requirement and acceptance criteria | Status | Evidence needed |
|----|------|------|------|
| R1 | Gem cutter reviews cut geometry and proportions (G2, G5). | **Needs external evidence** | Signed-off measurements per cut vs reference stones |
| R2 | Jewelry designers complete real tasks (ring with center stone, halo, pavé band, pendant) on Mac and Windows installers; failures logged in GLITCHES.md. | **Needs external evidence** | Installers (D2) first; then session notes per tester |
| R3 | Caster / printer bureau accepts exported files (STL/3MF) without repair. | **Needs external evidence** | A bureau's acceptance on 3 representative designs |
