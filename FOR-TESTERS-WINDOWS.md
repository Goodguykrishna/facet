# Facet: trying it on Windows

Facet is a jewellery CAD built from scratch: parametric like MatrixGold, laid out like Blender. This is an early
test build. Tell us everything that feels wrong, slow or confusing.

## Install
1. You need Windows 10 or 11 (64-bit) and a graphics card or chip with DirectX 11. Almost any PC from the last 10 years has one.
2. Run **`Facet-Setup-FIXED-v2.exe`**. Delete any older `Facet-0.6.0-Windows-x64.exe` first: that one is broken.
3. Windows will say **"Windows protected your PC"**. The test build isn't digitally signed yet.
   Click **More info → Run anyway**.
4. Click Next through the installer. Facet appears in the Start menu, and `.facet` files open in it.
   To remove it, use Settings → Apps → Facet Jewellery CAD → Uninstall.

## On a Mac instead
1. Open **Facet-Mac-Installer.dmg**. A window shows Facet and an Applications folder: drag Facet onto Applications.
   It runs on macOS 12 or newer, on Apple Silicon (M1–M4) and Intel Macs.
2. The first time, macOS says it can't check Facet for malware (the test build isn't notarised by Apple yet).
   Click **Done**, then go to **System Settings → Privacy & Security**, scroll down and click **Open Anyway**.
   You only do this once.
3. If macOS still refuses, open **Terminal** and paste:
   `xattr -dr com.apple.quarantine /Applications/Facet.app`
   then open Facet again.

## Five minutes with it
1. **Start from a template:** File tab → Templates → *Halo engagement ring*.
2. **Change the finger size live:** click the band's **Ring Rail** in History, press **F5** (or Tab), then drag the
   cyan handle on the ring, or type `size 9` in the command bar and press Enter. The centre stone, head and band all follow.
   **Enter** accepts the change, **Esc** puts it back.
3. **Change the stone:** select *Center Gem*, F5, pick a **Shape**, then a **Cut**, and set the size. The head refits itself.
4. **Make your own ring:** Curves → Circle, click the centre, then the radius. Ring → Ring from Curve.
   Gems → Gems on Surface, then click on the metal wherever you want a stone. Enter when done.
5. **Move things like Blender:** select something, press **G**, then **X**, type **2**, then Enter (moves exactly 2 mm).
   **R** rotates and **S** scales.
6. **Check it's makeable:** Analyze → Production Check, plus Metal Weights and the Gem Report.
   File → STL for Printing / 3MF / Tech Report (PDF).

## Keys
| Key | Does |
|---|---|
| F5 or Tab | Edit the selected object's settings (Enter = accept, Esc = cancel) |
| G / R / S | Move / rotate / scale (X Y Z lock an axis; type a number for an exact value) |
| Shift+A | Add menu at the cursor |
| F3 | Search any command |
| 1 / 3 / 7 / 5 | Front / right / top / perspective view |
| Z, ` | Shading and view pie menus |
| H, Alt+H | Hide, show all |
| Ctrl+Z / Ctrl+Y | Undo / redo |
| F6, F7 | Context menu, grid |

## What we want to hear
- Anything that doesn't work the way MatrixGold, Rhino or Blender trained you to expect.
- Anything slow (say what you did, and roughly how big the design was).
- Crashes. Facet keeps a recovery copy and offers it next time you open the app.
