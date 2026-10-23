# MatrixGold UI inventory vs Facet (researched 2026-10-23)

Sources: Gemvision MatrixGold 2019 Training Guide (64 pp), MatrixGold Quick Start Guide (incl. ribbon screenshots),
every release note 2.0 → 4.0.26152 (gemvision.com/matrixgold/release-notes), 22 Reddit threads (r/jewelryCAD,
r/jewelers, r/jewelrymaking). Clean-room: names and behaviour only, no assets copied.

Legend: ✅ have · 🟡 partial / different · ❌ missing · ➖ not applicable (needs NURBS kernel or Rhino itself)

## 1. Top: the Ribbon Toolbar

MatrixGold: **M** main menu · 14 categories · one row of large icons per category · ▾ command groups (variations) ·
⚡ lightning on every dynamic (parametric) command · search filters to a "Filtered Commands" row · ? help mode (click a
command → its help) · ⚙ ribbon settings (icon size, text on/off) · window buttons.

Categories, in order: **Curve · Surface · Solid · Tools · Gems · Settings · Cutters · Transform · Clayoo · Render · View · Mesh · Dimension · Analyze**
(+ Manufacturing and Misc commands live inside them).

| MatrixGold category | MatrixGold commands (named in guides / release notes) | Facet today |
|---|---|---|
| Curve | Line, Polyline (through points), Free-form curve (control pts / through pts), Arc, Circle, Ellipse, Rectangle, Polygon, Offset (both sides, number), Offset on Surface, Fillet (corners), Blend Curves, Curve from 2 Views, Extract Isocurve, Project (dyn), Change Seam (dyn), Rebuild (dyn), Flip (dyn), Curve on Object, Cleanup, Convert to arcs/lines | ✅ draw tools, Offset, Curve on Object, Fillet corners, Blend, Curve from 2 Views, Project, Change Seam, Rebuild, Flip · ❌ Offset on Surface, Isocurve, Convert |
| Surface | Extrude Curve, Loft (dyn), Revolve, Sweep 1, Sweep 2, Cap (dyn), Pull Push, Edge tools | ✅ Extrude, Loft, Revolve, Sweep 1 · ❌ Sweep 2, Cap, Pull Push · ➖ edge tools |
| Solid | Box, Sphere, Cylinder, Cone, Torus, Boolean (one-by-one, nudge), Pipe, Rope, Object on Curve, Object on Surface, Text Objects, Jali, Texture3D, Smart Pattern, Edit edges/faces/holes | ✅ primitives, Cone, Boolean, Pipe, Rope, Objects on Curve, Object on Surface, Milgrain · ❌ Jali, Texture3D, Smart Pattern, boolean one-by-one + nudge · ➖ edit edges/faces |
| Tools | Ring Rail, Outside Ring Rail, Bypass Ring Rail, Outside Bypass Ring Rail, Cathedral Ring Rail, Eternity, Profile Placer, Profile Cap, Dynamic Profile, Shank, Split Shank, Signet / Advanced Signet, Award Ring Builder, Bangle Rail, Matching Band Rail, Text Objects, Text on Curve, Gem Map, Tech Report, Gem Report, Ring Resizer, Hinge | ✅ Ring Rail, Outside Rail, Profile Placer, Shank (cathedral/split/bypass styles), Signet, Bangle Rail, Matching Band, Text, Tech Report, Gem Report · 🟡 Profile Cap (a Sweep option) · ✅ Ring Resizer · ❌ Eternity builder, Dynamic Profile, Text on Curve, Gem Map, Award Ring, Hinge, Advanced Signet |
| Gems | Gem, Gem Map, Gem Offset Curve, Gem On Curve, Gem List on Curve, Gems Between 2 Curves, Gem On Surface, Gem On Ring Rail, Gem Cutter Library, Gem Cutter, Gem View, Gem Guides, Gem Springs, Pavé, Halo (+override), Orient to Gem, Gem Override, Proxy Gem, MSR Gems, Custom Gem Builder / Gem Creator, Scanned Gem Converter, 3D Gem Labels, Tapered baguettes | ✅ most · ❌ Gem Map, Gem List on Curve, Gem Cutter Library, Gem View |
| Settings | Head (prong layouts, styles, wire mode), Bezel (chamfer, seat), Under Bezel, Gallery Rail, Prong Placer, Cluster Prong Placer, Smart Prong, Edit Prong, Add Prongs, Claw Prong, Prong on Surface, Static Surface Prong, Prong Guides, Pearl Cup, Bail | ✅ Head, Bezel, Under Bezel, Gallery Rail, Prong Placer, Prongs on Surface, Pavé Prongs, Pearl Cup, Bail · 🟡 Edit Prong (drag) · ❌ Cluster Prong Placer, Claw Prong, Prong Guides, Head wire mode |
| Cutters | Gem Cutter, Channel Cutter, Scallop Cutter, Micro Prong Cutter, Azure (Honeycomb) Cutters, Mirror Cutter, Cut to Ring Rail, Pull to Rail, Scoop | ✅ Gem, Channel, Scallop, Micro-prong, Azure, Mirror Cutter, Cut to Ring Rail · ❌ Pull to Rail (Scoop sits under Tools) |
| Transform | Move/Rotate/Scale, Dynamic Mirror, Polar Array, Bend, Twist, Taper, Shear, Smart Flow, Auto Base, MSR Objects, Center Objects, Radial Cage Edit | ✅ Move/Rotate/Scale, Mirror, Polar + Linear Array, Bend, Twist, Taper, Flow, Shear, Center Objects · ❌ Smart Flow + Auto Base, Radial Cage Edit |
| Clayoo | SubD organic modelling (primitives, push/pull, crease, library, QuadRemesh) | ❌ whole category |
| Render | Render Studio (materials, styles, backdrops, HDRs, passes, denoiser), Batch Render, Animation Studio (turntable), iJewel viewer | 🟡 Render window (CPU, 3 studios) · ❌ materials panel, batch render, animation, HDRI, denoiser |
| View | Viewports, Set C-Plane, Set Camera, Gem View, Surface View, Restore Viewports, Display modes | ✅ viewports, areas, display, workspaces · ❌ C-Plane set/undo, camera tools, Gem View, Surface View |
| Mesh | Mesh Repair, Boolean, Collapse, Extract hole boundary, QuadRemesh | ✅ Mesh Repair, Reduce, Check · ❌ QuadRemesh, hole boundary |
| Dimension | Linear / aligned / radius / diameter / angle dimensions, text, leaders | ✅ linear, angle, radius, diameter, text (live, follow the design) · ❌ leaders |
| Analyze | Distance, Angle, Length, Area, Volume, Bounding Box (live), Thickness Analysis (colour map), Metal Weights, Gem Report | ✅ Distance, Angle, Length, Area/Volume, Thickness (click), Bounding box, Production Check, Clash · ❌ thickness colour map |
| Manufacturing / Misc | Sprue, Sprue Dynamic, Ring Rail Support (dyn), Mesh Repair, Break History, CAM submission | ✅ Sprue (dyn), Ring Rail Support (dyn), Mesh Repair · ➖ Break History (Facet's history never has to break) · ❌ CAM submission |

Ribbon behaviour: ✅ ▾ command groups (fold automatically when the window is narrow) · ✅ ⚡ dynamic marker · ✅ search →
"Filtered Commands" row · ✅ ribbon settings (labels on/off, small icons; right-click) · ✅ **rendered 3D icons** (67, made by
Facet's own renderer from real builder scenes) · ❌ help mode (tooltips carry each command's description instead).

## 2. Main menu (the M)

MatrixGold File: New · Browse · Open · Save · **Save Small** · Save As · **Save As Small** · Import · Export · Collections ·
CAM submission · Exit. Edit: undo/redo/copy/paste. View: every panel on/off · **Reset Window Layout** · Save Window Layout ·
Restore Viewports. Help. Preferences (status bar contents, layers, display modes, materials, dynamic defaults…).

Facet: ✅ New/Open/Save/Save As/Import/Export/Recent/Print/Settings, panel toggles, workspaces, Job Details (⌘I), Reset
Window Layout · ➖ Save Small: a .facet stores parameters, not baked geometry, so it is already the small file · ❌ Collections,
status-bar preferences.

## 3. Left side

| MatrixGold | Facet |
|---|---|
| **Quick Commands**: drag commands in/out, multiple tabs (custom, templates import/export/share), tab colours, ⚡ marker, locked items | ✅ tabs (+, rename, delete), drag from the ribbon, drag to reorder, ⚡, reflows to the panel width |
| **Recent Commands** panel | ✅ Recent tab beside Projects |
| **Projects** (Job Bags): Master / Standard / Blank job bags with thumbnails, rename/delete, Content Manager, customer, designer, status colour, job number, CAD labour time, tags, search, images filter, open folder | ✅ thumbnails, customer under the picture, status dot, search (name/customer/job/designer/tags/status); job details + CAD time saved inside each .facet · ❌ Master/Standard job-bag templates |
| **Project Actions** (Full Save / Job Bag) | ❌ |
| **Collections** (reusable heads, elements) | ❌ |
| **Layers**: colour, eye, padlock, assign ▸, right-click colour = select layer, Show Additional Layers, per-layer material | ✅ colour/eye/lock/current, right-click ▸ Select Objects on Layer / Make Current / Move Selection Here / Colour / Rename · ❌ layer materials |
| **Display Modes**: left-click = active view, right-click = all views, drag to reorder, custom modes, many modes (Ghosted, Backface Highlight, GVRender…) | ✅ Material, Studio, Clay, Ghosted, Wire; click = active view, right-click = all views · ❌ reorder, custom modes |

## 4. Right side

| MatrixGold | Facet |
|---|---|
| **Dynamic Commands**: ⚡ list newest first, hover = cyan highlight in the view, ⋮ Style/Hide/Show/Rename/Delete/Duplicate, search, collapsible groups, Tab key | ✅ list, ⋮ menu, search, groups, hover = cyan highlight in every view |
| **Properties**: object type, count, layer, material, weight | 🟡 shows the selected command's parameters (Info tab partly) |
| **Gem Report** panel: by size / material, totals, SELECT button, only visible, export TXT | ✅ table, CSV, Select / double-click picks the stones; hidden objects never count |
| **Metal Weights** panel: g / dwt toggle, per alloy | ✅ |
| **Render Studio** panel: materials grid, styles, backdrops | ❌ (render window only) |
| **Tech Report** (4.0): summary with render grid, edit mode, customer, finger size, notes, Gem Map page, logo, PDF/CSV | 🟡 PDF with views, weights, stones, check, and the job line (customer, job, designer, status, finger size, CAD time, notes) · ❌ render grid, Gem Map page, logo |

## 5. Bottom

MatrixGold: version · job bag · project title · Auto-Hide · Grid Snaps · Ortho · **Planar** · Osnaps (End, Near,
**Point**, Mid, Cen, Int, Perp, Tan, Quad, **Knot**, **Vertex**, Project) · SmartTrack · Gumball · **Record History** ·
**Context Menu button** · Timer · **UI scale slider** · (prefs choose what shows).

Facet: ✅ workspace, file, timer, Grid Snaps, Ortho, Osnaps End/Near/Mid/Cen/Quad/Int/Perp/Tan/Gem, SmartTrack, Project,
Gumball, Dynamic Power · ❌ Auto-Hide toggle, Planar, Point/Knot/Vertex snaps, context-menu button, scale slider, choose
what shows.

## 6. What users say (Reddit) — where Facet can win

- "Prong placer crashes Rhino every time", "they broke more stuff than they fixed", "crashes as much as matrix gold does".
- "Too easy to break the history" (a boolean ends parametric editing); "you don't always want parametric forced on you".
- "Custom gems are often not compatible with head builder" (IndexOutOfRange in gvHead).
- Slow: "takes about 3 minutes to turn on"; needs a network connection; DRM locks out paying users.
- "Can't customise much", "can't add Rhino commands to the UI", "custom UI settings never load", "colour theming too dark, can't change".
- "Rendering… way more convoluted"; Smart Flow blows designs up when they leave the Auto Base.
- Price ($5–8k + subscription), thin Academy content, sub-D tool buttons without tooltips.
- Users who left went to JewelBeetle (faster start, history that doesn't break, responsive devs).

Facet answers to make loudly: history never breaks (booleans stay live), no crash in the setting builders (tested),
custom gems work with every setting, starts in seconds offline, full UI customisation that persists, light/dark themes,
one-click render.
