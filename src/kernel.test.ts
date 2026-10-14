// Run: node src/kernel.test.ts — asserts the kernel builds a valid ring and hits the speed gate.
import Module from 'manifold-3d';
import assert from 'node:assert';
import { initKernel, evaluate, defaultScene, toSTL, BUILDERS, SIZE_SYSTEMS } from './kernel.ts';

initKernel(await Module());

// size math: US 7 ≈ 17.32 mm
assert(Math.abs(SIZE_SYSTEMS.us.toDiameter(7) - 17.32) < 0.02);

const scene = defaultScene();
const { parts, stats } = evaluate(scene);
console.log('default ring:', { parts: parts.length, ...stats, metalGrams: +stats.metalGrams.toFixed(3), carats: +stats.carats.toFixed(3), ms: +stats.ms.toFixed(1) });
assert.deepEqual(stats.errors, []);
assert(parts.some((p) => p.role === 'metal') && parts.some((p) => p.role === 'gem'));
assert(stats.metalGrams > 1 && stats.metalGrams < 10, 'plausible 18K solitaire weight');
const center = parts.find((p) => p.nodeId === 'n2')!;
assert(Math.abs(center.weight - 1.0) < 0.15, `6.5 mm round ≈ 1 ct, got ${center.weight}`);
assert(stats.stones > 10);

// every cut builds
for (const cut of Object.keys((BUILDERS.gem.params[1] as any).options)) {
  const s = defaultScene(); s[1].params.cut = cut; s[1].params.ratio = cut === 'round' ? 1 : 1.5;
  const r = evaluate(s); assert.deepEqual(r.stats.errors, [], cut);
}

// speed gate: dense multi-row pavé all the way round
const big = defaultScene();
Object.assign(big[0].params, { topWidth: 8, bottomWidth: 8, topThick: 2, bottomThick: 2 });
Object.assign(big[3].params, { size: 0.8, gap: 0.1, rows: 8, startAngle: 22, span: 158 });
const r = evaluate(big);
console.log('speed gate:', { stones: r.stats.stones, ms: +r.stats.ms.toFixed(0), errors: r.stats.errors });
assert(r.stats.stones >= 500, 'need ≥500 stones for gate');
assert(r.stats.ms < 1500, 'pavé rebuild too slow');

const stl = toSTL(parts);
assert(stl.byteLength > 84);
console.log('ok');
