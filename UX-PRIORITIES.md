# Facet: user-experience priorities (2026-10-29)

The rule: **I click this, it does this, and I can see that it did.** If a click seems to do nothing, that is a
P0 bug, whatever the code does behind it.

How a jeweller meets Facet, in order: launch → splash → an empty or template design → pick a first command →
the command asks for something (a click, a curve, a value) → they give it → they adjust it → they accept → next
command → check (weights, report) → export / render. Every step must answer three questions on screen, where the
eyes are: **What is happening? What do I do now? How do I get out?**

## P0: blockers (a click looks dead, or the window traps you)

1. **Startup dialogs fight.** The crash-recovery question and the splash open together; neither can be clicked.
   → Recovery becomes a line inside the splash ("Recover last session" / "Discard"), never two windows.
2. **Commands that wait for a click look dead.** Gems on Surface, picking a curve, drawing, measuring: the only
   instruction is small text in the bottom bar. → A banner at the top of the 3D view, big and coloured, with
   the step, a **Done** and a **Cancel** button; the cursor changes; the status bar repeats the keys.
3. **Gem workflow needs scrolling.** Choosing a stone in the Gem Library, then its Create buttons are at the
   bottom of a long page. → The actions sit at the top, always visible; double-clicking a shape places it.
4. **The sidebar can't be closed** (only N, which nobody knows). → A visible collapse handle on its edge, and a
   tab to bring it back.
5. **Mouse doesn't do what Blender or MatrixGold users expect.** → Left-drag on empty space = selection box
   (both Blender and Rhino/MatrixGold); right-drag = orbit (MatrixGold), middle-drag / ⌥-drag = orbit
   (Blender); Shift = pan; trackpad: two fingers orbit, Shift pans, pinch zooms (Blender on a Mac).

## P1: it feels unfinished

6. **Facet's own look.** Blender's structure, but not Blender's colours: deeper graphite, a warm gold accent
   instead of Blender's blue, so it reads as its own product.
7. **Icons.** One consistent family: every jewellery command a rendered gold icon (the ones missing get
   rendered), interface glyphs one clean line set at one weight.
8. **Responsive layout.** Nothing cut off, overlapping or needing sideways scroll at 1280 × 800, 1440 × 900
   and 1920 × 1080; panels shrink gracefully; long names elide with a tooltip.
9. **Properties without hunting.** The selected object's main values first, then the rest folded; no page that
   needs scrolling to reach its buttons.

## P2: MatrixGold functions still missing (from MATRIX-UI-INVENTORY.md)

Radial Cage Edit · Hinge · Award Ring builder · Jali / Texture3D · Clayoo sub-D · render denoiser + HDRI ·
Collections (reusable parts) · job-bag templates · Planar / Point / Vertex snaps · Gem Cutter Library ·
Gem List on Curve · Offset on Surface / Isocurve · Pull to Rail · Dynamic Profile.

## How each fix is checked

A selftest step that does what a person does (real clicks and keys), and a screenshot looked at by eye at
1440 × 900, before it counts as done.

## Status (2026-10-29, local build, not uploaded)

Done and tested: P0 1–5 (recovery in the splash · command banner with Done / Cancel / fixes · Gem Library
actions first, double-click adds · sidebar handle · Blender + MatrixGold mouse, right-click menu), P1 6
(Facet palette: graphite + gold), P1 7 (one rendered icon family: 40 more icons; Ring Rail Support and Ring
Resizer still plain), P1 8 at 1280 × 800 (status hints give way; nothing else cut off).

Next: P1 9 (Properties: main values first), then the P2 MatrixGold list in order.

## 2026-10-29 (2): from the jewellery designer's session. These come FIRST, in this order

**A. Bug: stones always draw as wireframe**, whatever shading is chosen. → Solid / Material / Rendered show
real stones; only Wireframe and X-ray show their facet lines (an overlay can still force it).

**B. "Rendered" shading that is the real render, live in the 3D view** (Blender's Rendered mode): the path
tracer refining in the view, restarting when the view or the design changes, so what you see is what the photo
will be.

**C. Free design from scratch, any piece (necklace, bracelet, earrings, pendants), with full control**
(99 % of work is custom; templates are the 1 %). The necklace walkthrough must be fast:
1. a **Neckline / Necklace Rail**: round, oval, U, V or a drawn shape; length in inches / cm (16″, 18″, 20″…);
   drop; male or female neck sizes; edited live like a ring rail
2. **symmetry while drawing**: draw one half, the other half appears mirrored and stays an exact live copy
3. **Mirror** that works on curves, gems and metal alike and stays live
4. along any curve: **stones, links, beads, settings** (graduated sizes), centre drop / pendant placement
5. every point and value editable afterwards (control points, F5)
The same walkthrough for a bracelet (wrist sizes) and earrings (a pair: one built, the other mirrored).

**D. A KeyShot-style Render workspace inside Facet**: clicking Render turns the window into a studio:
- the live render filling the centre, the camera you see is the camera that renders
- **Environment**: studio presets, brightness, rotation, backdrop colour / gradient / transparent
- **Lighting**: preset rigs (soft box, rim, sparkle for diamonds), each light's strength and position
- **Materials**: metals (alloys, polished / satin / brushed / hammered), stones (any colour, clarity), drag or
  click onto a part
- **Cameras**: several saved cameras, lens (mm), depth of field (focus by clicking, aperture), framing guides
- **Output**: size presets, quality, PNG / transparent background, batch views, turntable

## 2026-10-29 (3): designer's second pass: done, and what is still missing

Done (local build, selftest 0 failures, audit 0 problems):
- Navigation like Blender: orbiting a Top / Front / Right view turns it to perspective; no trackpad slide after the
  fingers lift; Preferences ▸ Navigation (orbit speed, invert, auto perspective, momentum, zoom to mouse)
- Command line hidden: **/** opens it, Esc closes; a number typed with something selected still sets its value
- Snap to the world centre (Origin) and snap names beside the cursor (Centre, Origin, End, Gem centre…)
- Drag handles: a round grip + arrow facing the camera (was a tilted square with an X)
- Sidebar: drag its edge to resize / close (Blender); a small ‹ tab only while it is closed
- Smoothness: Object ▸ Shade Smooth / Auto Smooth / Flat; Mesh ▸ Smooth / Subdivide (keep shape, or round off
  at the same weight)
- Render workspace (KeyShot's Project window: Scene, Material, Environment, Lighting, Camera, Image + Library),
  Studios (saved look + camera), Performance mode, denoiser
- Header: labelled Snap pill; quieter toggles; rail icons re-rendered

Still missing, in order:
1. **Freeform necklace / bracelet / earrings** (section C above): neckline rail with shapes and sizes, symmetry
   while drawing, live Mirror for curves + gems + metal, graduated stones / links / beads along a curve
2. Renderer: environment rotation, background colour / transparent PNG, ground shadows, each light's strength and
   position, depth of field (the Render workspace shows and saves these already), sharper stone facets
3. MatrixGold 3.9–3.11: Dynamic Power Toggle (recalculate on demand), Quick Command tags, Proxy Gem (edit many
   gems through one), Azure cutters (mini head for custom stones)
4. Earlier P2 list: Radial Cage Edit, Hinge, Award Ring, Jali / Texture3D, Clayoo sub-D, Collections, job-bag
   templates, Planar / Point / Vertex snaps, Gem Cutter Library, Offset on Surface / Isocurve, Pull to Rail,
   Dynamic Profile
5. Ring Resizer icon still reads like Ring Rail
