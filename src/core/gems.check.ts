import Module from 'manifold-3d';
import { initGeo, cleanup } from './geo.ts';
import { gemTemplate, gemCutter } from './gems.ts';
import { GEM_SHAPES } from './data.ts';
initGeo(await Module());
const t0 = performance.now();
const r = gemTemplate({ cut: 'diamond', shape: 'round', L: 6.5, W: 6.5, depth: 61.5, stone: 'diamond' });
console.log('round 6.5', r.carat.toFixed(3), 'ct  tris', r.mesh.tri.length / 3, 'crown%', (r.crown / 6.5 * 100).toFixed(1), 'pav%', (r.pav / 6.5 * 100).toFixed(1), 'gird%', (r.girdle / 6.5 * 100).toFixed(1), (performance.now() - t0).toFixed(0), 'ms');
// industry reference sizes (round brilliant, ideal): 1.0 mm ≈ 0.005 ct, 3.0 ≈ 0.10, 4.1 ≈ 0.25, 5.2 ≈ 0.50, 6.5 ≈ 1.00, 8.2 ≈ 2.00
for (const [d, ref] of [[1, 0.005], [3, 0.1], [4.1, 0.25], [5.2, 0.5], [6.5, 1], [8.2, 2]]) {
  const g = gemTemplate({ cut: 'diamond', shape: 'round', L: d, W: d, depth: 61.5, stone: 'diamond' });
  console.log(`  ${d} mm → ${g.carat.toFixed(3)} ct (chart ${ref})`);
}
for (const [k, s] of Object.entries(GEM_SHAPES)) {
  const [L, W] = s.presets[Math.floor(s.presets.length / 2)];
  const g = gemTemplate({ cut: 'diamond', shape: k, L, W, depth: s.depth, stone: 'diamond' });
  const c = gemCutter({ cut: 'diamond', shape: k, L, W, depth: s.depth, stone: 'diamond' }, 'hug');
  console.log(k.padEnd(9), `${L}x${W}`.padEnd(8), g.carat.toFixed(3), 'ct', 'vol', g.volume.toFixed(1), 'cutter tris', c.tri.length / 3);
}
console.log('cab', gemTemplate({ cut: 'cabochon', shape: 'oval', L: 10, W: 8, depth: 40, stone: 'emerald' }).carat.toFixed(2), 'pearl', gemTemplate({ cut: 'pearl', shape: 'round', L: 8, W: 8, depth: 100, stone: 'pearl' }).carat.toFixed(2));
cleanup();
