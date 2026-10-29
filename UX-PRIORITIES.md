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
