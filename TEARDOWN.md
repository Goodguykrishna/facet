# Matrix Gold teardown + Facet gap analysis (2026-10-15)

**Sources:**
- Gemvision's official *MatrixGold Software Training Guide* (64 pages, 2019) and *Quick Start Guide*
- Stuller's 3.10 release post
- The MatrixGold 4 review on JewelModel
- McNeel (Rhino) forum threads

Everything below about Matrix comes from these documents. Nothing was decompiled.

---

## 1. How Matrix Gold actually works

### 1.1 It is not one program, it's a layer on Rhino

- **Rhino underneath:** Rhino supplies the geometry (exact NURBS curves and surfaces, B-rep solids), the 4 viewports, snaps, gumball, layers and file I/O.
- **Matrix on top:** about 60 **Dynamic Commands** (`gv*`, e.g. `gvRingRail`, `gvHead`), plus panels (Dynamic Commands, Gem Report, Metal Weights, Projects, Render Studio).
- **Matrix's real value:** jewellery-specific *Dynamic Commands* chained together by **Parametric History**.

### 1.2 The object model is CURVE-FIRST, not shape-first

Matrix never has a "ring shank" button. A ring is built from small linked pieces:

```
Ring Rail (curve = finger circle, size + region)
 ├─ Outside Ring Rail (top/side/bottom thickness)          ← curve
 ├─ Profile Placer @ position 0.0, mirrored (w, h, profile) ← cross-section curves on the rail
 ├─ Profile Placer @ position 0.5 (w, h)                    ← taper comes from different profiles
 │    └─ Sweep 1 (rail + profiles, closed, caps)            ← the shank surface
 └─ Gem on Ring Rail (Z offset, Y offset, count, spacing, tilt, rotation)
      ├─ Head (prong layout, heights, 4 levels of control)
      ├─ Gem Cutter / Halo / Bezel / Gallery Rail …
      └─ Gem Guides, Gem Offset Curve …
```

Each node is a Dynamic Command with **typed inputs** (curve / gem / surface / object), shown in its panel as "Input Boxes". When an upstream value changes, downstream nodes recompute.

Example from the official Quick Start: change the finger size to 9 and *"the center gem lifts up to keep the same distance… the Head and Profiles will also adjust."* Change the gem to an 8.5 × 6.5 oval and the head refits.

### 1.3 How you interact

1. Start a command from the ribbon, or **pre-select** the input object first.
2. The **command line prompts** for each input ("select the Gem…") and you finish each with Enter.
3. A **live preview** appears. You adjust it three ways:
   - sliders in the Dynamic Command panel
   - typed values
   - **Viewport Control Handles (VPCH)**: arrows and dots you drag in the 3D view, e.g. the head's "Overall Height" arrow or a profile's "Profile Height" arrow
4. **Enter** commits.
5. Later, select the object and press **F5** (or click "Edit" in the Dynamic Commands list) to reopen it.
6. Hovering an entry in the Dynamic Commands list highlights its geometry in cyan.
7. Each entry's "kebab" (⋮) menu has **Style** (save/load **StyleSheets** = parameter presets), Hide, Show, Rename and Delete.

Some builders have **levels**. Head: L1 whole head → L2 all prongs/all rails → L3 one prong (click its white sphere) → L4 one rail.

### 1.4 Interface

- **Ribbon:** the Main Menu ("M"), then categories **Gems · Settings · Tools · Curves · Surface · Solid · Transform · Cutters**. Command groups (▾ variants), command search, and a ⚡ filter that shows only dynamic commands.
- **Four viewports:** Top, Front, Right and Perspective. 1 mm grid with 5 mm majors, **Z up**. Right-drag rotates the perspective view; Shift+right-drag pans.
- **Panels (dockable, floatable, tabbable):**
  - **Modelling:** Dynamic Commands, Dynamic Groups, Layers (lock/hide/colour), Properties (type, count, layer, material, weight), Quick Commands, Recent Commands, Display Modes
  - **Production:** Gem Report, Metal Weights (g / dwt)
  - **Files and render:** Projects, Project Actions, Render Studio
- **Status bar:** Auto-Hide, Grid Snap, Ortho, Planar, **Osnaps** (End, Near, Point, Mid, Cen, Int, Perp, Tan, Quad, Knot, Vertex, Project), SmartTrack, **Gumball**, Record History, and a UI scale slider.
- **Hotkeys:**

  | Key | Action |
  |---|---|
  | F4 | World origin |
  | F5 | Edit history |
  | F6 | Context menu |
  | F7 | Grid |
  | Ctrl+Shift+F1 / Ctrl+F2 | Mirror X / mirror Y |

### 1.5 Projects (the business side, which jewellers love)

- **Projects:** each holds **Job Bags** (an export of the selection) and **Master Job Bags** (a full save with thumbnail).
- **Collections:** reusable heads and signature pieces.
- **Content Manager:** per project it stores customer, designer, status colour, job number and **CAD labour time**.
- **"Save Small":** saves geometry only, without history.

### 1.6 Complete command inventory

| Category | Command | What it does | Key parameters |
|---|---|---|---|
| Tools | **Ring Rail** | Finger circle | Size + **14 regions** (US, UK, CH, DE, EU, FI, FR, HK, JP, PT, TW, Ø mm, Ø in, circumference mm/in) |
| Tools | Outside Ring Rail | Offset rail | Top / side / bottom thickness |
| Tools | Cathedral Ring Rail | Cathedral rail + outside rail | Bridge, point on rail, gumball blend, thicknesses |
| Tools | Bypass / Bypass Outside Ring Rail | Split bypass | X/Y overlap, X/Y bend, thicknesses, Y scale |
| Tools | Split Shank | Half shank mirrored, with channel gems | Gem split start/end, spacing, metal start/end, wall, gem overlap |
| Tools | **Profile Placer** | Cross-section on a curve | Position 0–100%, width, height, profile library, **profile editor**, mirror, 9 placement methods, auto-sweep preview |
| Tools | Profile Cap | Domed end cap | Dome thickness, flip |
| Tools | Text Objects / Text on Curve | Solid text | Font, size, depth, bold/italic, spacing, start/end, roll, alignment |
| Gems | **Gem** | Stone | Cut type **Diamond / Gem / Cabochon / Pearl** × ~25 shapes, **preset size chart** (ct, L, W, D), manual L/W/D/% |
| Gems | Gem on Ring Rail | Gem positioned off the rail | Count, spacing, Z/Y offset, mirror, tilt, angle, rotation, placement method |
| Gems | **Gems on Curve** | Stone line | Start/end %, count, spacing method (min / min-scaled / fixed), **taper middle/end**, orientation (origin / Y / down), roll, tilt, flip, mirror |
| Gems | **Gem on Surface** | Click-to-place stones | U/V, placement (table/girdle/culet), roll, offset-distance guide curve, per-gem edit/delete |
| Gems | Gem Guides / Gem Offset Curve | Construction lines and curves around the girdle | Spacing, Z offset, corner blend |
| Gems | Halo | Cluster around a centre stone | Metal/channel toggles, profile, corner blends, spacing, angle, prong style (prong/bar/auto), corner prongs, channel walls |
| Gems | Orient to Gem | Copy objects onto many gems | Uniform/non-uniform scale |
| Settings | **Head** | Prong head | Layout, height above girdle, overall height, X/Y angle, bend, profiles, head size, prong type (profile / lookup / force-V), base style (default / point / cut-to-culet), rail count, **4 control levels** |
| Settings | Bezel / Under Bezel | Bezel cup | Profile, girdle offset, position, angle, height, top/bottom thickness, **seat angle/height/length**, dome |
| Settings | Gallery Rail | Rail under the gem | Profile, offset, position, angle, height, thickness |
| Settings | **Prong Placer** | Prongs for gem lines/groups | **6 layouts** (shared, single, pair, four, staggered ×2), bars, corner and end prongs |
| Settings | Prong on Surface | Click-to-place prongs | Diameter, taper, dome, height, rotation |
| Settings | Pearl Cup | Cup + stem (+ post) | Coverage %, dome, stem |
| Settings | Bail | Bail + jump ring | Two profiles on a torus rail, jump ring Ø |
| Cutters | Gem Cutter | Seat cutter | Top length, table X offset, girdle thickness, seat length, bottom length |
| Cutters | Channel Cutter | Channel along a gem line | Start/end width %, height %, cap type (capped / round / flat / sharp) |
| Cutters | Micro Prong Cutter | Micro-pavé prong cuts | Profile, length %, bend, start/mid/end size, between gems, auto taper |
| Cutters | Scallop Cutter | Scalloped bezel | Count, inside/outside size, angle, offsets |
| Curves | Blend Curves, Curve from 2 Views, Extract Isocurve, Fillet, Offset (5 corner styles), **Curve on Object** (4.0) | Construction curves | — |
| Surface | Sweep 1, Sweep 2, Pull Push (emboss/deboss) | Surfaces | Closed, caps, maintain height, seam |
| Solid | Boolean (live), Pipe, Rope, Object on Curve | Solids | — |
| Transform | Dynamic Mirror, Polar Array (+ extra arrays, spheric), Taper, Twist, Shear, Smart Flow (+ Auto Base) | History-preserving deforms | — |
| Production (3.x–4.0) | Pavé / AutoPave, **Scoop** (hollowing), **Azure/Honeycomb cutters**, **Thickness Analysis**, Tech Report, Metal Weights | — | — |
| Workflow (3.x–4.0) | Custom Gem Builder, Scanned Gem Converter, Prong Guides, **Multi-Prong Edit**, **Duplicate with params**, Award Ring Builder, Autosave, offline 12 h | — | — |

### 1.7 Matrix's weak spots (our openings)

- **Platform and price:**
  - Windows only, with no Mac app; Parallels on Apple Silicon breaks it.
  - $5,995, plus **$695/yr** membership.
  - Online licence; offline for 12 h maximum.
- **Old versions abandoned:** support for Matrix 9 and RhinoGold ended in 2022.
- **History problems:** "complex history trees can become heavy". Many operations *break* history (they recommend saving a Master Job Bag first).
- **Mesh/NURBS prong toggle:** halo and prong-placer prongs are meshes during editing and must be manually switched to NURBS before booleans or they fail.
- **Limited halo:** only round and princess side stones.
- **Rendering is weak:** gems look "almost invisible" in Rendered mode.
- **Gaps in help:** none in-app for dynamic commands. Slow start, crashes with Rhino 8, licence pop-ups.

---

## 2. Facet v0.1: honest audit

**Verified by measurement:**

| # | Problem | Severity |
|---|---|---|
| 1 | Head + shank exported as **two overlapping shells**, not one solid. Bad STL for casting. | Critical |
| 2 | Weight **double-counts the 6.28 mm³ overlap** (+0.1 g, about 3%). That's money on every quote. | Critical |
| 3 | Ring sizes: only 4 systems. India/Japan are approximations; Matrix has 14 exact regions. A wrong size means a wrong ring. | Critical |
| 4 | Gems are hulls of 16/48-gon rings, **not real facet patterns** (a round brilliant has 57 facets). Renders and seats look fake. | High |

**Architecture: why it can never reach Matrix as built:**

| # | Problem | Severity |
|---|---|---|
| 5 | Shape-first builders ("Ring Shank" monolith) instead of **curve-first**. No rails, profiles or sweeps, so no cathedral, bypass, split shank, custom profiles or reuse. | Critical |
| 6 | No typed dependency graph: one hard-coded `evaluate()` with 4 types. Every edit rebuilds the whole scene. | Critical |
| 7 | No **Viewport Control Handles**. You can't pull anything in 3D. | Critical |
| 8 | No **gumball**, no move/rotate/scale, no snaps, no Osnaps, no curves to draw on. | Critical |
| 9 | No command flow (pick inputs → preview → Enter), no pre-selection, no F5 edit. | High |
| 10 | Single perspective view. No Top/Front/Right 4-view, no 1/5 mm grid labels. | High |
| 11 | Y-up world. Matrix/Rhino are **Z-up**, so files exchanged with Rhino or printers come out rotated. | High |
| 12 | No profile library or profile editor, no StyleSheets (presets), no layers, no groups. | High |
| 13 | Missing **~45 of ~60** Matrix commands (section 1.6). | High |
| 14 | Pavé is a fixed arc on the band only. No gems on curve or surface, no click placement, no taper, no prong placer. | High |

**Production and output:**

| # | Problem | Severity |
|---|---|---|
| 15 | Head geometry is crude: a square base plate, prongs not shaped by profiles, no V-prongs for corners, no per-prong control. | High |
| 16 | No **gem–gem / gem–prong clash check**, thickness analysis or printability check. | High |
| 17 | Render is screen-space glass. Diamonds don't sparkle; no internal reflections or caustics. | High |
| 18 | No projects, job bags, customers, labour time or tech report. | Medium |
| 19 | No .3dm/.obj/.3mf import/export. STL only, Y-up. | Medium |
| 20 | No dwt units, no carat chart presets, no custom gem shapes. | Medium |
| 21 | Not packaged: no installer, no signing, Windows build untested. | Medium |
| 22 | Small UI faults (emoji eye icon, no tooltips on parameters, no dockable panels). | Low |

**Verified OK:**
- Pavé seats, the centre seat and prong notches have zero gem–metal clash.
- The 529-stone pavé speed gate holds (0.68 s).
- Kernel memory is cleaned per build.

---

## 3. What has to change: Facet core v2 architecture

1. **Typed scene graph (DAG).** Nodes have typed ports: `curve`, `profile`, `surface`, `solid`, `gem[]`, `frame`.
   - Every builder is a pure function: inputs + params → outputs.
   - **Incremental recompute:** only dirty nodes and their downstream nodes rebuild, with a per-node cache.
2. **Curve kernel (ours).** NURBS curves (exact circles, splines, offsets, blends, frames along a curve). Curve maths is small and fully ownable. Surfaces are tessellated sweeps; solids and booleans go through Manifold. **Hybrid: exact curves, watertight mesh solids.** OCCT for STEP comes later.
3. **Z-up world** in mm, matching Rhino and Matrix.
4. **Command system.** Ribbon category → command → input prompts in a command bar → live preview → Enter. Pre-select support, F5 edit, Esc cancel.
5. **Viewport Control Handles.** Builders declare handles (linear arrows, points, angles) bound to parameters; dragging edits the value live.
6. **Gumball + snaps.** Move/rotate/scale, grid snap, object snaps (end, mid, cen, near, quad, int).
7. **4-view layout.** Top/Front/Right/Perspective, maximise toggle, 1/5 mm grid.
8. **Real gems.** True facet layouts per cut (round brilliant 57/58, princess, oval, emerald step cut, …), proportions from published ideal grades, a carat preset chart, and a custom gem builder.
9. **Production truth.** Final metal = **union of all metal** before weight and export. Clash checker, thickness analysis, tech report.
10. **Gem renderer.** A dedicated ray-traced gem shader (internal bounces, dispersion) so diamonds sparkle in the live viewport. This is the "Octane" part.

## 4. Better than Matrix

- **Native Mac + Windows**, offline forever, about 1 s startup.
- **History never breaks.** Every node stays editable, and booleans and deforms are history nodes too.
- **No mesh/NURBS toggle.** Prongs are always boolean-ready (Manifold output is watertight by construction).
- **Halo works with any centre shape** and any side-stone shape.
- **Live production panel.** Weight in every alloy plus live gold price → instant quote, clash and thickness warnings while you design.
- **Ray-traced gems in the viewport.** No separate render app needed.
- **In-app help on every builder** (Matrix has none for dynamic commands).
- **India first:** IS/ISO sizes, 22K, ₹ quotes, Hindi/Gujarati UI later.

## 5. Build order with acceptance tests

| Milestone | Delivers | Acceptance test |
|---|---|---|
| **M1 Core v2** | DAG + incremental eval, Z-up, curve kernel, Ring Rail (all regions), Outside Rail, Profile Placer + profile library, Sweep, Gem (real facets, chart), Gem on Ring Rail, Head v2, metal union + correct weight | **Replay Matrix's own Quick Start exactly:** rail → gem on rail (6 mm, Z 1.5) → head → 2× profile placer (2.4 / 1.7 mm) → sweep → finger size 9 → gem to 8.5×6.5 oval → everything follows |
| **M2 Interaction** | Command bar flow, VPCH, gumball, snaps, 4-view, F5 edit, StyleSheets | Build the M1 ring without touching the side panel |
| **M3 Settings** | Bezel, under bezel, gallery rail, halo (any shape), prong placer (6 layouts), pearl cup, bail | Halo engagement ring + bezel pendant |
| **M4 Gem layout** | Gems on curve (taper, spacing methods), gem on surface (click), channel / micro-prong / scallop cutters, pavé auto-fill | Tapered eternity, micro-pavé halo |
| **M5 Rails + deforms** | Cathedral, bypass, split shank, mirror, polar array, taper, twist, flow, text | Split-shank cathedral ring |
| **M6 Production** | Clash, thickness, scoop/honeycomb, tech report, projects/job bags, .3dm/.3mf | Print-ready file from a real client job |
| **M7 Render** | Ray-traced gem viewport, studio presets, turntable | Side-by-side vs a KeyShot render |
