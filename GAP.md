# Facet vs MatrixGold / Blender: honest gap list (2026-10-15)

Sources: Gemvision MatrixGold Quick Start Guide and 2019 Training Guide (64 pages), read in full.

## 1. The Matrix principle we skipped: the Dynamic Command lifecycle
Matrix: a command opens in the **Dynamic Command panel** with a live preview. Parameters change three ways:
the slider, a typed value, or **Viewport Control Handles (VPCH)** dragged in the view. **Enter commits, Esc cancels**.
Re-open any object with **Edit** or **F5**. The **Dynamic Commands** list shows every command, newest on top,
with a ⋮ menu (Style, Hide, Show, Rename, Delete). **StyleSheets** save a command's settings for reuse.
The **command line** prompts each step ("select the ring rail") and takes typed values.

Facet today: parameters apply instantly, with no commit or cancel and no rollback. There are no VPCH (only the gumball),
no F5, no command line, no StyleSheets, and the history list isn't the Matrix Dynamic Commands list.

## 2. Matrix panels we don't have
- Left panels: Projects / Job Bags (thumbnails, Master Job Bag), Quick Commands (drag to customise),
  Recent Commands, Dynamic Groups, Project Actions.
- Command Groups (the ▾ on an icon opens related commands). UI scaling slider. Display mode per viewport
  (left click) or all viewports (right click).
- Status bar aids missing: Auto-Hide, Point / Int / Perp / Tan / Knot / Vertex osnaps, SmartTrack, Project,
  Record History, Context Menu.
- Hotkeys: F4 global centre, F5 edit, F6 context menu, F7 grid, Ctrl+F1/F2 mirror, Ctrl+A/C/V/X.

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
- Almost no key bindings.
- The left side was only a tool strip.

## 5. QA we have not done (must become permanent tests)
- Stress: 50 / 500 rings open, 500 windows, 5,000-node history, 1,000 undo/redo, huge arrays, memory ceiling.
- Monkey test: random clicks and keys for N minutes. Any crash, hang or console error is a failure.
- Edit while evaluating, close a window mid-evaluation, save during a rebuild, corrupt or old files.
- Visual QA: auto-frame and auto-render every template and test design from several angles on several
  backgrounds into a contact sheet, to catch pieces that don't fit the frame, z-fighting, black renders and missing stones.
- Ask "what breaks it?" for every feature, and log the answers in GLITCHES.md.

## Order of work
1. Dynamic Command lifecycle (commit / cancel / F5 / VPCH / command line / Dynamic Commands list / StyleSheets).
2. Blender shell (areas, editors, workspaces, headers, T/N panels, properties tabs, keymap, pies, modal G/R/S).
3. Matrix side panels (Projects/Job Bags, Quick Commands, Recent Commands, Dynamic Groups).
4. QA program (stress, monkey, visual contact sheets) run on every build; only then new features.
