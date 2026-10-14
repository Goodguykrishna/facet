// Manifold bridge + plain-array mesh helpers.
import { garbageCollectManifold, cleanup } from 'manifold-3d/lib/garbage-collector.js';
import { applyFrame, type Frame, type V3 } from './math.ts';

export let W: any;
export function initGeo(wasm: any) { wasm.setup(); W = garbageCollectManifold(wasm); }
export { cleanup };

/** Plain triangle mesh (safe to cache and post to the UI; never holds wasm memory). */
export type Mesh = { pos: Float32Array; tri: Uint32Array };

export function fromMan(m: any): Mesh {
  const g = m.getMesh(), n = g.numProp, src = g.vertProperties;
  const pos = new Float32Array((src.length / n) * 3);
  for (let i = 0, j = 0; i < src.length; i += n, j += 3) { pos[j] = src[i]; pos[j + 1] = src[i + 1]; pos[j + 2] = src[i + 2]; }
  return { pos, tri: new Uint32Array(g.triVerts) };
}
export function toMan(mesh: Mesh) {
  const m = new W.Mesh({ numProp: 3, vertProperties: mesh.pos, triVerts: mesh.tri });
  m.merge();
  return W.Manifold.ofMesh(m);
}
export function meshVolume(mesh: Mesh) {
  const P = mesh.pos, T = mesh.tri;
  let v = 0;
  for (let t = 0; t < T.length; t += 3) {
    const a = T[t] * 3, b = T[t + 1] * 3, c = T[t + 2] * 3;
    v += P[a] * (P[b + 1] * P[c + 2] - P[b + 2] * P[c + 1]) - P[a + 1] * (P[b] * P[c + 2] - P[b + 2] * P[c]) + P[a + 2] * (P[b] * P[c + 1] - P[b + 1] * P[c]);
  }
  return v / 6;
}
export function transformMesh(mesh: Mesh, f: Frame): Mesh {
  const pos = new Float32Array(mesh.pos.length);
  for (let i = 0; i < pos.length; i += 3) {
    const p = applyFrame(f, [mesh.pos[i], mesh.pos[i + 1], mesh.pos[i + 2]]);
    pos[i] = p[0]; pos[i + 1] = p[1]; pos[i + 2] = p[2];
  }
  return { pos, tri: mesh.tri };
}
/** Copy one mesh to many frames in plain JS (Manifold's rotate is ~1 ms/call; this is ~100× faster). */
export function instances(mesh: Mesh, frames: Frame[]): Mesh {
  const nv = mesh.pos.length / 3, nt = mesh.tri.length;
  const pos = new Float32Array(frames.length * mesh.pos.length), tri = new Uint32Array(frames.length * nt);
  frames.forEach((f, i) => {
    for (let v = 0; v < nv; v++) {
      const p = applyFrame(f, [mesh.pos[v * 3], mesh.pos[v * 3 + 1], mesh.pos[v * 3 + 2]]);
      pos.set(p, (i * nv + v) * 3);
    }
    for (let k = 0; k < nt; k++) tri[i * nt + k] = mesh.tri[k] + i * nv;
  });
  return { pos, tri };
}
export function concat(meshes: Mesh[]): Mesh {
  const pos = new Float32Array(meshes.reduce((s, m) => s + m.pos.length, 0));
  const tri = new Uint32Array(meshes.reduce((s, m) => s + m.tri.length, 0));
  let po = 0, to = 0;
  for (const m of meshes) {
    pos.set(m.pos, po);
    for (let k = 0; k < m.tri.length; k++) tri[to + k] = m.tri[k] + po / 3;
    po += m.pos.length; to += m.tri.length;
  }
  return { pos, tri };
}
export const hullMesh = (pts: V3[]) => fromMan(W.Manifold.hull(pts));

/**
 * Loft rings of equal length into a watertight solid.
 * loop=true: rings wrap around (closed ring sweep). loop=false: first/last rings are capped with fans.
 */
export function loft(rings: V3[][], loop: boolean): Mesh {
  const n = rings.length, m = rings[0].length;
  const pos: number[] = [];
  for (const r of rings) for (const p of r) pos.push(p[0], p[1], p[2]);
  const tri: number[] = [];
  const last = loop ? n : n - 1;
  for (let i = 0; i < last; i++) {
    const i2 = (i + 1) % n;
    for (let j = 0; j < m; j++) {
      const j2 = (j + 1) % m;
      const a = i * m + j, b = i * m + j2, c = i2 * m + j, d = i2 * m + j2;
      tri.push(a, c, b, b, c, d);
    }
  }
  if (!loop) {
    for (const [ri, flip] of [[0, true], [n - 1, false]] as [number, boolean][]) {
      const c = [0, 0, 0];
      for (const p of rings[ri]) { c[0] += p[0] / m; c[1] += p[1] / m; c[2] += p[2] / m; }
      const ci = pos.length / 3;
      pos.push(c[0], c[1], c[2]);
      for (let j = 0; j < m; j++) {
        const a = ri * m + j, b = ri * m + ((j + 1) % m);
        if (flip) tri.push(ci, b, a); else tri.push(ci, a, b);
      }
    }
  }
  const mesh = { pos: new Float32Array(pos), tri: new Uint32Array(tri) };
  if (meshVolume(mesh) < 0) for (let t = 0; t < mesh.tri.length; t += 3) { const x = mesh.tri[t + 1]; mesh.tri[t + 1] = mesh.tri[t + 2]; mesh.tri[t + 2] = x; }
  return mesh;
}
