# Facet requirements matrix

The single place that says what Facet must do, what it does today, and what evidence backs each status.
Updated with every milestone. A requirement is **Done** only when it is implemented, tested, and verified on
each platform it names. Writing the code, a passing unit test, or a Linux-only build is not enough.

**Status:** Done · Partial (what exists and what's missing is stated) · Open · **Needs external evidence**
(this environment can't produce it; the exact evidence needed is listed).

**Platforms:** L = Linux (developer build here; not a shipped platform) · M = macOS · W = Windows. Results: ✓ verified, ✗ failing,
– not run. macOS and Windows results come from CI runners (`.github/workflows/ci.yml`) unless marked "device".

Last updated: 2026-10-16.

---

## F. Foundation: data safety and security

| ID | Requirement and acceptance criteria | Status | Code | Tests / checks | L | M | W | Risks / limits |
|----|------|------|------|------|---|---|---|------|
| F1 | **Save never loses the previous file.** A failed write (full disk, crash, failed swap) leaves the old file intact and reports the error. No fixed temp name; symlinks not followed. | Done (Linux) | `Document::save` (QSaveFile) | document_test: RLIMIT_FSIZE full-disk, planted symlink | ✓ | – | – | QSaveFile on Windows uses ReplaceFile; to verify in CI |
| F2 | **Crash recovery.** Unsaved work survives a crash or power loss: periodic autosave to a recovery file, offered on next launch, removed after a normal save/close. | Open | — | — | – | – | – | Data loss since last manual save today |
| F3 | **Untrusted project files can't hang, crash or exhaust the app**, on every input path (open, paste, StyleSheets): size, step count, ids, layers, types, NaN, counts, embedded mesh, point lists, text. A refused file leaves the open design untouched. | Done (Linux) | `Document::fromJson/open`, `facet::sanitize`, limits in `graph.h`, builder checks | core_test + document_test hostile/boundary cases | ✓ | – | – | No fuzzing campaign yet (F9) |
| F4 | **Imported meshes are validated and bounded** (STL binary/ASCII, OBJ): size, triangle count, NaN, bad indices; same limit for meshes embedded in projects. | Done (Linux) | `Document::meshData`, `importedMesh` builder | document_test import cases; core_test embedded limit | ✓ | – | – | |
| F5 | **Exports match the design on screen**: STL/OBJ/CSV/PDF wait for the current rebuild or refuse; partial files never written. | Done (Linux) | `MainWindow::waitForCurrentResult`, `Document::exportStl` | document_test export guard | ✓ | – | – | |
| F6 | **Closing a design mid-rebuild is safe.** | Done (Linux) | `Document` engine ownership | document_test under ASan (original code: use-after-free) | ✓ | – | – | |
| F7 | **Undo/redo is exact and bounded.** Restores exactly; no in-band markers; big values stored once and freed when unused; 500 steps. | Done (Linux) | `Document::Snapshot` | document_test marker text, 4.5 MB mesh freed | ✓ | – | – | |
| F8 | **Old files keep opening with the same result** (format migrations tested). | Partial | `facet::upgrade` | Gems on Curve rows migration tested | ✓ | – | – | Only one migration so far; no corpus of old files |
| F9 | **Fuzzed file inputs**: random/mutated .facet, STL, OBJ for N minutes without crash or hang (sanitizers on). | Open | — | — | – | – | – | |
| F10 | **Every builder option is safe**: each builder, every option at min/max/each choice, builds or reports why, within a memory and time budget. | Open | `core_test --params` | Sweep was OOM-killed at ~14 GB; root cause under investigation | ✗ | – | – | A UI-reachable option may exhaust memory |
| F11 | **Legacy Electron prototype** not exploitable if kept: path boundary, navigation, IPC sender, dependency advisories. | Partial | `legacy/electron/main.cjs` | Node checks of guards | – | – | – | Electron app not launched here; decide whether to delete `legacy/` |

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
| W9 | **Measurement and inspection**: distance, point thickness, clash check, weights by alloy, gem report. | Partial | `analysis.cpp`, Viewport tools | core_test clash | ✓ | – | – | See P1–P4 for production checks |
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
| P1 | **Whole-model minimum wall thickness** with configurable limit per process (cast / resin / direct metal); report thinnest spots; view them. | Open | — | — | – | – | – | Today: one clicked point vs fixed 0.6 mm |
| P2 | **Prong checks**: diameter ≥ limit, height over girdle, coverage. | Open | — | — | – | – | – | |
| P3 | **Stone seat and clearance**: each stone seated (seat cut present), no stone–metal or stone–stone collision, minimum gap between stones. | Partial | `findClashes` | core_test | ✓ | – | – | Clash only; no seat-presence or minimum-gap rule |
| P4 | **Export gate**: one checklist (pass / warn / fail) before STL export and in the tech report: non-empty, watertight, no failed steps, P1–P3 results, plus the list of conditions Facet can't verify. Never "print-ready" from watertightness alone. | Partial | `MainWindow::exportStl`, tech report | — | ✓ | – | – | No checklist UI yet |
| P5 | **Shrinkage compensation** per alloy/process on export. | Open | — | — | – | – | – | |

## U. User interface

| ID | Requirement and acceptance criteria | Status | Code | Tests / checks | L | M | W | Risks / limits |
|----|------|------|------|------|---|---|---|------|
| U1 | **Viewport-first default**: the main viewport takes 70–80 % of the window area at the default size. | Open | `MainWindow::buildViewports` | Measured: four views ≈ 56 % of width | – | – | – | |
| U2 | **Areas**: split, join, swap, maximize; choose each area's editor (3D view, history, properties, layers, gems, report). | Open | — | — | – | – | – | Fixed 2×2 grid + docks today |
| U3 | **Workspaces**: named layouts for jewelry tasks (Model, Stones & Settings, Production, Presentation), switchable, user-editable. | Open | — | — | – | – | – | |
| U4 | **Layouts persist** across sessions; reset to default available. | Open | — | — | – | – | – | |
| U5 | **Tool feedback**: active tool and next step shown in the viewport/status; keyboard hints; consistent controls. | Partial | prompt bar, status keys | selftest | ✓ | – | – | |
| U6 | **Discoverability**: command search, menus, context menus. | Done (Linux) | Ribbon search, menus, pies | audit 118 commands | ✓ | – | – | |
| U7 | **Every command and button works** (audit) on each platform. | Partial | `runAudit` | audit 0 problems | ✓ | – | – | |
| U8 | **Visual style**: palette proposed for user review, not chosen unilaterally. | Open | — | — | – | – | – | Logo work preserved as approved |

## X. Exchange and exact geometry

| ID | Requirement and acceptance criteria | Status | Code | Tests / checks | L | M | W | Risks / limits |
|----|------|------|------|------|---|---|---|------|
| X1 | **STL / OBJ export and import** round-trip within tolerance. | Partial | `Document::exportStl/meshData`, `MainWindow::exportObj` | import tests | ✓ | – | – | No export→import round-trip test |
| X2 | **3MF export** (units, multiple objects, materials) readable by slicers. | Open | — | — | – | – | – | |
| X3 | **3DM (Rhino) exchange**: export meshes (and later NURBS) readable by Rhino/MatrixGold; import 3DM meshes. | Open | — | — | – | – | – | Needs openNURBS; Rhino-side verification needs a Rhino user |
| X4 | **STEP / IGES exchange** for CAM and suppliers. | Open | — | — | – | – | – | Faceted STEP possible via OCCT; exact B-rep needs a NURBS kernel (X5) |
| X5 | **Exact (NURBS / B-rep) geometry** for precise surfaces. | Open | — | — | – | – | – | Architectural: Facet is mesh-based (Manifold). No claim of exact CAD until implemented |

## Q. Performance

| ID | Requirement and acceptance criteria | Status | Code | Tests / checks | L | M | W | Risks / limits |
|----|------|------|------|------|---|---|---|------|
| Q1 | **Targets defined first** for small / medium / large designs: open, save, rebuild p50/p95, memory, viewport frame time p50/p95, with 1, 5, 20 open designs. | Open | — | — | – | – | – | |
| Q2 | **Benchmark harness** produces those numbers reproducibly. | Open | — | — | – | – | – | |
| Q3 | **Measured on defined Mac and Windows hardware.** | **Needs external evidence** | — | — | – | – | – | CI runners are VMs (no real GPU); real device runs needed |
| Q4 | **Clash check** fast on dense pavé. | Done (Linux) | `findClashes` | benchmark 1.8–5× vs original | ✓ | – | – | |

## D. Delivery

| ID | Requirement and acceptance criteria | Status | Code | Tests / checks | L | M | W | Risks / limits |
|----|------|------|------|------|---|---|---|------|
| D1 | **Builds and tests pass on macOS and Windows** (core, document, UI self-test). | Open | `.github/workflows/ci.yml` | CI run 1 failed at configure (GuiPrivate, fixed) | ✓ | – | – | |
| D2 | **Installers**: macOS DMG with the app; Windows installer; both bundle Qt and dependencies. | Open | — | — | – | – | – | |
| D3 | **Clean-machine install**: install, launch, open/save a design, export, uninstall, on a machine without Qt or dev tools. | Open | — | — | – | – | – | |
| D4 | **.facet file association** (double-click opens Facet) on both platforms. | Open | — | — | – | – | – | |
| D5 | **Signing**: macOS Developer ID signature + notarization; Windows Authenticode. | **Needs external evidence** | `tools/package-mac.sh` (ad-hoc) | — | – | – | – | Needs Apple Developer account and a Windows code-signing certificate |
| D6 | **Updates / uninstall** behave cleanly (reinstall over, uninstall leaves no files except user data). | Open | — | — | – | – | – | |

## R. Domain review and user testing

| ID | Requirement and acceptance criteria | Status | Evidence needed |
|----|------|------|------|
| R1 | Gem cutter reviews cut geometry and proportions (G2, G5). | **Needs external evidence** | Signed-off measurements per cut vs reference stones |
| R2 | Jewelry designers complete real tasks (ring with center stone, halo, pavé band, pendant) on Mac and Windows installers; failures logged in GLITCHES.md. | **Needs external evidence** | Installers (D2) first; then session notes per tester |
| R3 | Caster / printer bureau accepts exported files (STL/3MF) without repair. | **Needs external evidence** | A bureau's acceptance on 3 representative designs |
