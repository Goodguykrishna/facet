# Facet vs MatrixGold / Blender: honest gap list (2026-10-15)

Sources: Gemvision MatrixGold Quick Start Guide and 2019 Training Guide (64 pages), read in full.

> **Status, 2026-10-16:** sections 1 and 4 were written before Facet 0.6. The Dynamic Command lifecycle now exists
> (see the updated "Facet today" below). The Blender shell in section 3 is still missing: the four-view grid is fixed,
> with no areas to split, join or switch, and no workspaces. See `AUDIT-2026-10-16.md` for the full review.

## 1. The Matrix principle we skipped: the Dynamic Command lifecycle
Matrix: a command opens in the **Dynamic Command panel** with a live preview. Parameters change three ways:
the slider, a typed value, or **Viewport Control Handles (VPCH)** dragged in the view. **Enter commits, Esc cancels**.
Re-open any object with **Edit** or **F5**. The **Dynamic Commands** list shows every command, newest on top,
with a ⋮ menu (Style, Hide, Show, Rename, Delete). **StyleSheets** save a command's settings for reuse.
The **command line** prompts each step ("select the ring rail") and takes typed values.

Facet today (0.6): a command opens as a live edit session: **Enter accepts, Esc cancels**, and the accepted edit is one
undo step. **F5** / double-click / Tab reopens the selected object. **Viewport Control Handles** resize rings and stones in
the view. The **command line** prompts each pick and takes typed values ("size 9"). **StyleSheets** save and apply a
command's settings. Outside an edit session values are locked. Still different from Matrix: the History panel is not the
full Dynamic Commands list (no ⋮ menu per entry).

## 2. Matrix panels we don't have
- Left panels: Projects / Job Bags (thumbnails, Master Job Bag), Quick Commands (drag to customise),
  Recent Commands, Dynamic Groups, Project Actions.
- Command Groups (the ▾ on an icon opens related commands). UI scaling slider. Display mode per viewport
  (left click) or all viewports (right click).
- Status bar aids missing: Point / Int / Perp / Tan / Knot / Vertex osnap choices, SmartTrack, Project,
  Record History, Context Menu. (Auto-Hide of consumed inputs exists.)
- Hotkeys still missing: F4 global centre. Mirror uses Ctrl+Shift+F1 (X) and Ctrl+F2 (Y); Ctrl+F1 is reserved for folding the ribbon. (F5 edit, F6 context menu, F7 grid and Ctrl+C/V/X exist in 0.6.)
- Status bar: snap, ortho, object snap and gumball toggles exist in 0.6; SmartTrack, Project and Record History do not.

## 3. Blender UI: what "like Blender" means
- Every area is an editor that can be split or joined and switched to any type (3D View, Outliner, Properties,
  Dynamic Commands, Gem Studio, Layers, Projects, Reports).
- Workspace tabs (Modeling / Gems / Render / Report).
- Each 3D view has a header (View, Select, Add, shading), a T toolbar and an N sidebar inside it.
- Properties editor with a vertical icon tab column.
- Status bar shows the keys for the current tool.
- Keyboard-first: Shift+A add menu, F3 search, G/R/S with X/Y/Z axis keys and typed numbers, X delete,
  H / Alt+H hide, numpad views, Z / ` pie menus, A select all, double-click to rename.

## 4. Glitches / UX already visible
- Gem Library showed Cut before Shape (fixed: shape first, cuts drawn in the chosen shape).
- Almost no key bindings (fixed in 0.6: Blender keymap with G/R/S + axis + typed values, H / Alt+H, Shift+A, F3, pies).
- The left side was only a tool strip (still true).
- Gem thumbnails drew the mesh triangulation as if it were facet lines (fixed 2026-10-16: only real facet junctions).

## 5. QA we have not done (must become permanent tests)
- Stress: 50 / 500 rings open, 500 windows, 5,000-node history, 1,000 undo/redo, huge arrays, memory ceiling.
- Monkey test: random clicks and keys for N minutes. Any crash, hang or console error is a failure.
- Edit while evaluating, close a window mid-evaluation, save during a rebuild, corrupt or old files.
  (2026-10-16: close mid-build, save on a full disk, export during a rebuild, damaged / hostile files and a 5,000-step
  history are now automated in `tests/document_test.cpp` and `tests/core_test.cpp`. The rest is still open.)
- Visual QA: auto-frame and auto-render every template and test design from several angles on several
  backgrounds into a contact sheet, to catch pieces that don't fit the frame, z-fighting, black renders and missing stones.
- Ask "what breaks it?" for every feature, and log the answers in GLITCHES.md.

## Order of work
1. Dynamic Command lifecycle (commit / cancel / F5 / VPCH / command line / Dynamic Commands list / StyleSheets).
2. Blender shell (areas, editors, workspaces, headers, T/N panels, properties tabs, keymap, pies, modal G/R/S).
3. Matrix side panels (Projects/Job Bags, Quick Commands, Recent Commands, Dynamic Groups).
4. QA program (stress, monkey, visual contact sheets) run on every build; only then new features.
