# Performance: targets and measurements

Targets were set **before** the first measurement (2026-10-16), from what a designer notices: a click that
answers within a tenth of a second feels immediate, a rebuild of a second is tolerable while editing, and a
view that drops under 30 frames per second while orbiting feels sticky. The clash benchmark in
`GLITCHES.md` measures one check; it says nothing about the application as a whole.

`Facet --perf <dir>` measures everything below in one run and writes `<dir>/perf.json`. CI runs it on Linux,
macOS and Windows. CI machines are shared virtual machines with software or virtual graphics, so their
numbers are a floor for regressions, not the experience on a designer's computer: the targets are judged on
real hardware (see "Still needed").

## Designs

| Size | Design | Stones | Triangles shown | Build (one core, Linux) |
|---|---|---|---|---|
| S | Solitaire template (rail, centre stone, 4-prong head, comfort shank) | 1 | 54 k | 0.35 s |
| M | Tennis bracelet template (51 stones, 4 prongs each, rails) | 51 | 112 k | 0.68 s |
| L | Pavé dome: 18 mm dome, 0.9 mm stones seated over a 15 mm region, beads between them | ≈150 | 490 k | 5.9 s |

Several open designs (1, 5, 20 windows) cycle through the templates (solitaire, tennis, halo, eternity,
pendant, necklace, stud, cluster).

## Targets

p95 = 95th percentile of the repeated runs; "full" edits change the first step (everything rebuilds),
"last-step" edits change only the final step.

| # | Metric | S | M | L |
|---|---|---|---|---|
| T1 | Open: file chosen → design built and drawn, p95 | ≤ 1.5 s | ≤ 2.5 s | ≤ 10 s |
| T2 | Save, p95 | ≤ 0.25 s | ≤ 0.25 s | ≤ 0.25 s |
| T3 | Full edit → rebuilt and drawn, p95 | ≤ 1.0 s | ≤ 1.5 s | ≤ 8 s |
| T4 | Last-step edit → rebuilt and drawn, p95 | ≤ 0.5 s | ≤ 0.5 s | ≤ 3 s |
| T5 | Longest UI stall while a design rebuilds (event loop, max) | ≤ 100 ms | ≤ 100 ms | ≤ 250 ms |
| T6 | Frame interval while orbiting, p95 (GPU hardware) | ≤ 33 ms | ≤ 33 ms | ≤ 50 ms |
| T7 | Memory (resident) with 1 / 5 / 20 designs open | ≤ 400 MB / ≤ 900 MB / ≤ 2.5 GB | | |
| T8 | Open 5 / 20 designs at once → all built | ≤ 10 s / ≤ 30 s | | |
| T9 | Memory returned after closing 20 designs (resident after ÷ before opening them) | ≤ 1.5 | | |

## Measurements

### Baseline, 2026-10-16 (commit after 7136247), Linux container: 4 threads, llvmpipe (software) graphics, Qt 6.12

| # | S | M | L |
|---|---|---|---|
| T1 open → drawn | 0.66 s ✓ | 1.51 s ✓ | 9.59 s ✓ |
| T2 save | 0.010 s ✓ | 0.017 s ✓ | 0.016 s ✓ |
| T3 full edit | 0.60 s ✓ | 1.37 s ✓ | 10.4 s ✗ |
| T4 last-step edit | 0.53 s ✗ | 1.38 s ✗ | 10.1 s ✗ |
| T5 longest UI stall | 71 ms ✓ | 128 ms ✗ | 501 ms ✗ |
| T6 frame p95 (software) | 39.7 ms | 62.3 ms | 237 ms |

| # | 1 open | 5 open | 20 open |
|---|---|---|---|
| T7 memory | 869 MB ✗ | 1504 MB ✗ | 3340 MB ✗ |
| T8 all built | – | 3.4 s ✓ | 16.5 s ✓ |
| UI stall while they build | 129 ms | 825 ms | 8353 ms |
| T9 after closing 20 | 2945 MB, ×3.66 of before ✗ | | |

What this shows:
- **A last-step edit costs as much as a full rebuild** (S 0.53 vs 0.60 s, L 10.1 vs 10.4 s): the steps that
  run after every edit (joining the metal, cutting every seat, the checks) dominate, so nothing earlier is
  saved by the cache.
- **The UI thread stalls** while results arrive: half a second per edit of the large design, over 8 s while 20
  designs finish building. Work done on the UI thread when a result is shown must move off it or be split.
- **Memory is not given back** after closing designs (×3.7). Allocator retention or a leak: to be told apart
  with a leak checker.
- Frame times are from a software rasteriser and say nothing about a GPU.

Per-platform results from CI are in the `perf-<os>` artifacts (`perf.json`).

## Still needed

- Runs on a designer's Mac (Apple silicon) and Windows laptop with a GPU: CI has none, so T6 is recorded there
  but not judged.
- A design with thousands of stones (a full pavé bangle) once the pavé tools place that many.
