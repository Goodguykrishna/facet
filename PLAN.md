# Facet: Master Plan (v3, 2026-10-15)

**The idea in one line:** Matrix Gold's workflow + Blender's UI + Octane-class gem render + Houdini-style procedural nodes, in one app. Mac first, Windows second.

Working name: TBD. Never use "Matrix", "Gold" or "Gemvision".

---

## 1. Research findings

Sources: vendor pages, Stuller/Gemvision announcements, the McNeel (Rhino) forum, Blender forums, and Indian trade press. Reddit is blocked from this environment, so Reddit threads are still unread. See the gaps at the end of this section.

| Finding | What it means for us |
|---|---|
| MatrixGold is **Windows-only** and requires Rhino 8. Full licence is about **$5,995** (includes Rhino), plus paid memberships. | Price and platform are the two biggest openings. |
| Stuller **ended support for Matrix 9 and RhinoGold on 2022-08-31**. RhinoGold users are stuck on Rhino 6 ("RhinoGold no longer receives updates, so I'm limited to R6"). | A large group of orphaned Matrix 9 / RhinoGold users is looking for a home. They are target #1. |
| Mac users who switch **lose Matrix** and fall back to plain Rhino ("just switched to Mac so I'm going to straight Rhino without Matrix… commands in Matrix I relied on"). | There is direct, unmet demand for Matrix-style builders on Mac. |
| Matrix via **Parallels on Apple Silicon breaks** (Clayoo DotNet error on Windows 11 ARM). | Even the workaround is fragile. |
| MatrixGold 4.0 (May 2026) headline features: **offline for up to 12 h**, duplicate parametric elements, multi-prong edit, custom gem builder, award ring builder, curve-on-object. | An always-online licence annoys users. Ours works fully offline, always. Their "new" features are our v1 baseline. |
| Complaints include Matrix being **slow to start**, Rhino 8 + MatrixGold 3 **crashes**, and "logged in on another device" licence pop-ups. | Fast startup, stability and no-nag licensing are selling points. |
| Users ask for a **"heaviest part / casting weight distribution"** tool. | Casting analysis is a "better than" feature. |
| Rhino rendering mode leaves gems looking **"almost invisible"**; real renders need a separate tool (KeyShot, V-Ray). | A built-in gem-accurate render removes a $1000+ extra purchase. |
| India: Mumbai, Surat, Jaipur, Coimbatore and Kolkata hubs are trained on **MatrixGold and JewelCAD**. Surat job ads ask for Matrix + JewelCAD + ZBrush. | Indian sizes, 22K, INR pricing and Hindi/Gujarati UI later. Sculpt is required (the ZBrush slot). |
| Blender + JewelCraft is the free Mac option, but Blender lacks the specialist builders, and its NURBS is weak for precise boolean work. | Blender is the right base. The jewellery layer is what's missing, and that's our product. |

**Gaps still to research:** Reddit threads, the JewelCAD Pro user base, and 5–10 direct interviews with Indian CAD designers. The interviews matter most; your contacts at Kajiji/Estro can supply them.

---

## 2. Core decision (final, 2026-10-15): our own app, written from scratch

Facet is a standalone desktop app with one codebase for both Mac and Windows. It is not a Blender add-on or a Blender fork. We borrow ideas from Blender (UI layout, scrubbable fields, outliner), from Matrix (builders + live recall) and from Octane/Houdini (render, procedural), and write the code ourselves.

| Layer | Choice | Licence |
|---|---|---|
| Desktop shell | Electron (the same approach as Plasticity CAD) | MIT |
| Viewport / render | three.js, PBR + transmission/dispersion gems. A path tracer comes later. | MIT |
| Solid kernel | **Manifold** (WASM): booleans, hulls, volumes, watertight output | Apache-2 |
| NURBS / STEP (v2) | opencascade.js (OCCT WASM) | LGPL (dynamic link, fine for closed source) |
| Builders | `src/kernel.ts`: our own parametric builders, pure functions of params | ours, closed |
| UI | `src/main.ts`: vanilla TS, Blender-style dark shell | ours, closed |

Closed source and fully ours: no GPL, so we can sell licences normally.

## 3. Architecture (as built)

```
electron/main.cjs   window, app:// file server, save/open dialogs, --shot=PATH screenshot mode
src/main.ts         UI: menus, toolbar, viewport, outliner, properties, report, undo, files
src/worker.ts       runs the kernel off the UI thread (latest edit wins)
src/kernel.ts       builders: shank, gem (7 cuts), prong head, pavé; sizes, metals, stones, STL
src/kernel.test.ts  `npm test`: weights, carats, every cut, 500-stone speed gate
```

**Speed trick:** Manifold's rotate costs ~1 ms per call, so pavé copies one stone/cutter mesh into every position in plain JS and builds one solid per batch (a checkerboard split when copies could touch). 529 stones are cut and beaded in 0.68 s on the M4.

**Commands:** `npm test` · `npm run app` (build + open) · `npm run shot` (headless screenshot).

## 4. Version 1 feature list (Matrix 9 + MatrixGold 4 parity)

**Gems**
- [ ] Gem library: round, princess, oval, marquise, pear, emerald, cushion, heart, asscher, radiant, trillion, baguette, lozenge, hexagon, trapezoid, rose cut, cabochon, briolette
- [ ] Custom gem builder (outline + crown/pavilion angles)
- [ ] mm ↔ carat by stone density
- [ ] Gem on surface, gem on curve, gem on point
- [ ] Automatic seat cutters per cut (girdle gap, seat depth, hole)
- [ ] Gem material library with real refractive index + dispersion

**Rings**
- [ ] Sizes: US, UK, EU/ISO, **India**, Japan, Swiss ↔ inner diameter; resize the whole ring in one click
- [ ] Shank builder: profile × rail, variable profiles along the rail, taper, twist
- [ ] Profile library (comfort fit, D, flat, knife-edge, court…)
- [ ] Split shank, bypass, cathedral, tapered shoulders
- [ ] Eternity / half-eternity builder (auto stone count for size)
- [ ] Signet + award ring builder (text, logo, shapes)

**Settings**
- [ ] Head builder: prong count/shape/taper, gallery rails, basket, under-bezel
- [ ] Prongs: claw, round, V, double, tab. Multi-prong edit.
- [ ] Bezel builder (full/half/tapered, any outline)
- [ ] Halo builder (single/double/hidden, follows any centre stone)
- [ ] Channel builder
- [ ] **Pavé**: UV pavé, auto-fill region, gap/size gradient, beads and prongs between stones, cutters, live stone count
- [ ] Milgrain / bead along edge

**Pieces**
- [ ] Earrings: posts, backs, hoops, lever-backs, huggies
- [ ] Pendant + bail builder
- [ ] Bracelet / bangle (oval sizes), tennis bracelet builder
- [ ] Chain / link builder (cable, curb, rope, box…)
- [ ] Text / monogram (font → solid, wrap on ring)

**Editing**
- [ ] Builder recall/edit (live inputs), duplicate with parameters
- [ ] Curve on object, gumball, snaps, mm grid
- [ ] Sculpt for organic work (Blender sculpt + jewellery brushes)
- [ ] .3dm import/export (rhino3dm), STL, 3MF, OBJ. STEP in v2 via OCCT.

**Production**
- [ ] Metal weight by alloy: 9/10/14/18/22/24K yellow/white/rose, Pt950, Pd, Ag925
- [ ] Gem report + bill of materials (CSV/PDF)
- [ ] Print check: watertight, min wall, min prong Ø, thin-feature heat map
- [ ] Casting shrinkage compensation per alloy
- [ ] Watertight STL export with auto-merge of all parts (Manifold)

**Render**
- [ ] One-click studio: white, black, gradient, lifestyle HDRIs
- [ ] Gem + metal materials (Cycles), caustics preset
- [ ] Turntable video, 360 spin, catalogue batch render

---

## 5. Version 2: "better than all of them"

1. **Offline forever + no device nags.** Licence check never blocks work.
2. **Native Mac + iPad** (Apple Pencil sketch → curves → builder). Windows + NVIDIA OptiX at the same time.
3. **Casting analysis:** heaviest-part map, sprue placement suggestions, metal flow warnings. Users asked for this on the Rhino forum.
4. **Instant customer quote:** live gold rate (INR/USD) × weight + gem cost + labour → branded PDF/WhatsApp share.
5. **AI:** photo or sketch → builder parameters; text → starting design; auto-pavé "fill this nicely".
6. **Catalogue mode:** one design → every metal colour × centre size × ring size variant, batch rendered.
7. **Builder marketplace:** designers sell node-group builders (we take a cut).
8. **Speed SLA:** builder edit < 100 ms, 500-stone pavé rebuild < 1 s. Publish benchmarks.

---

## 6. Risk register (what can break the whole thing)

| # | Risk | Severity | Mitigation |
|---|---|---|---|
| 1 | **GPL**: someone redistributes our app for free | High | Revenue from cloud, assets, support and brand (section 2). Accept rebuilds; out-ship them. |
| 2 | **Legal attack from Stuller** (trademark, trade dress, copied assets) | High | Clean-room only. Own names, icons and gem meshes. Never decompile Matrix. IP lawyer review before launch. |
| 3 | **Jewellers find Blender's UI scary** | High | A jewellery-only workspace by default. Matrix-style keymap. Builder panels instead of nodes. Test with real designers every 2 weeks. |
| 4 | **Boolean failures** on hundreds of cutters (non-manifold input) | High | Generate every builder output manifold by construction. Pre-check before boolean. Keep cutters as instances until export. Add an auto-repair pass. |
| 5 | **Viewport slow** with 1000+ stones | Med | Instancing, LOD gem mesh in viewport, realise only at export. |
| 6 | **No exact NURBS / STEP**: some CNC/CAM shops require it | Med | v1 targets resin printing (about 90% of jewellery manufacturing uses STL). v2 adds an OCCT bridge for STEP. |
| 7 | **Gem render not Octane-level** (caustics are weak in path tracers) | Med | Cycles dispersion + MNEE shadow caustics + curated HDRIs. Benchmark against KeyShot images. Spectral rendering later if needed. |
| 8 | **Blender upstream changes** break our fork | Med | Keep logic in the extension, small core patches, follow LTS only, run CI against Blender main nightly. |
| 9 | **Importing customers' Matrix files** (.3dm NURBS + Matrix metadata) | Med | rhino3dm geometry import. Matrix builder history can't be recovered (proprietary), so import geometry as static parts and document it. |
| 10 | **Precision/units mistakes** cause wrong ring sizes and an expensive recast | High | mm-locked template, sizes from published standards with unit tests, printed size-gauge test ring before release. |
| 11 | **Data loss / crashes** | High | Autosave every 2 min, crash recovery, .blend versioning. Never write a file in place without a backup. |
| 12 | **Mac signing/notarization, Windows SmartScreen** | Low | Apple Developer ($99/yr), Windows code-signing cert (~$200–400/yr). Set up at Stage B. |
| 13 | **Switching cost**: designers' muscle memory is Matrix | High | Matrix-like command names + keymap, a "Matrix habits" cheat sheet, YouTube tutorials in Hindi/English. |
| 14 | **Solo-developer bus factor** | Med | Everything in git, documented builders, tests per builder. |
| 15 | **Compute**: the Blender fork build needs ~50 GB + long compiles | Low | Stage A needs no compile. Stage B builds on the M4 (16 GB OK, slow). Add CI runners later. |

---

## 7. What it needs

| Item | When | Cost |
|---|---|---|
| Blender 5.2 LTS (official download) | Now | Free |
| Xcode Command Line Tools, git, cmake | Stage B | Free |
| ~50 GB disk for the Blender source + libs | Stage B | — |
| Apple Developer account | Before first public build | $99/yr |
| Windows PC or VM + code-signing cert | Windows release | ~$300/yr |
| 5–10 working jewellery CAD designers as testers | From week 2 | Free/paid |
| Desktop resin printer access (test prints) | Stage A end | Existing vendor |
| IP lawyer review | Before launch | One session |
| Domain + brand name + trademark filing | Before launch | ~₹10–20k |

---

## 8. Phases

| Phase | Weeks | Output | Gate |
|---|---|---|---|
| **A0 Speed gate** | 1 | Headless test: 300/500/1000 cutter Manifold boolean on the M4 | < 1 s for 500. Fail → C++ pavé solver path. |
| **A1 Core builders** | 2–6 | Extension: gems + cutters, sizes, shank builder, head/prong, bezel, weight, STL export | A designer builds a solitaire start to finish. |
| **A2 Pavé + halo** | 7–10 | Pavé suite, halo, eternity, channel, milgrain, print check, report | Pavé band + halo ring print cleanly. |
| **A3 Pieces + render** | 11–16 | Earrings, pendant/bail, bracelets, chains, text/signet, render studio, .3dm import | 5 benchmark pieces done faster than in Matrix by test designers. |
| **B1 Fork + brand** | 17–22 | Branded Blender fork, jewellery workspace, keymap, Mac signed build | Private beta (Mac). |
| **B2 Windows + cloud** | 23–30 | Windows build, quotes/price feed, asset store | Paid beta. |
| **C Beyond** | 30+ | Section 5 | Revenue, Matrix switchers. |

---

## Sources
- MatrixGold product + pricing: https://gemvision.com/matrixgold
- Matrix/RhinoGold end of support: https://www.stuller.com/matrix
- MatrixGold 4.0 features (May 2026): https://blog.rhino3d.com/search/label/RhinoGold
- Rhino 8 + MatrixGold crash thread: https://discourse.mcneel.com/t/rhino-8-crash/193912
- McNeel forum search (Mac switchers, RhinoGold stuck on R6, Parallels ARM error, heaviest-part request): https://discourse.mcneel.com/search?q=matrixgold
- Jewellery CAD comparison: https://www.iigsouth.com/jewelry-cad-software-comparison/
- All3DP jewellery CAD roundup: https://all3dp.com/2/jewelry-cad-software-3d-design-jewelry/
- Indian market (GJSCI MatrixGold workshop): https://gjepc.org/solitaire/?p=17204
- JewelCraft: https://github.com/mrachinskiy/jewelcraft
- Blender NURBS limits for jewellery: https://blenderartists.org/t/is-there-any-addon-can-make-modeling-this-jewelry-easier/1344558
