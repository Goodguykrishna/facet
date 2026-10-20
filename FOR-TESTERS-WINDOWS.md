# Facet: trying it on Windows

Facet is a jewellery CAD built from scratch, with a Blender-inspired layout. This is a test build; its Windows
installer and desktop hardware compatibility are still being validated.

## Install
1. The current CI package is named **`Facet-0.6.0-Windows-x64.exe`**. Download it from the latest successful
   Windows build artifact. `Facet-Setup-FIXED-v2.exe` is not produced by the current build and must not be used
   to test the current source.
2. The CI checks run on Windows Server 2022. Windows 10/11 x64 are intended desktop targets, but have not yet
   been verified on a representative set of physical PCs. A DirectX 11 capable graphics device is required.
3. The test build is unsigned, so Windows may show **"Windows protected your PC"**. Do not proceed if the file
   name or download source differs from the current build artifact; report the SmartScreen warning and build ID.
4. Run the installer and complete its prompts. Facet should appear in the Start menu, and `.facet` files should
   open in it. If a supposedly clean PC reports an existing installation, cancel and report the exact prompt and
   build ID. The current installer’s upgrade flow checks Facet’s uninstall registration; the message alone does
   not prove that an application file is present.
   To remove it, use Settings → Apps → Facet Jewellery CAD → Uninstall.

## On a Mac instead
1. Open **`Facet-0.6.0-macOS.dmg`** from the latest successful macOS build artifact. A window shows Facet and an
   Applications folder: drag Facet onto Applications. The build targets macOS 12 or newer, for Apple Silicon and
   Intel, but CI currently runs on macOS 14 only; older macOS releases and physical Intel Macs still need testing.
2. The first time, macOS says it can't check Facet for malware (the test build isn't notarised by Apple yet).
   Click **Done**, then go to **System Settings → Privacy & Security**, scroll down and click **Open Anyway**.
   You only do this once.
3. If macOS still refuses, stop and report the exact message and build ID. Do not remove the quarantine flag.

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
