// Gem geometry: true facet layouts, girdle outlines, seat cutters. Local frame: girdle centre at origin,
// table toward +Z, length (L) along +Y, width (W) along +X.
import { W, fromMan, hullMesh, meshVolume, toMan, type Mesh } from './geo.ts';
import { GEM_SHAPES, STONES } from './data.ts';
import { DEG, type V2, type V3 } from './math.ts';

export type GemSpec = { cut: 'diamond' | 'cabochon' | 'pearl'; shape: string; L: number; W: number; depth: number; stone: string };
export type GemTemplate = {
  key: string; mesh: Mesh; volume: number; carat: number;
  girdle: number; crown: number; pav: number; // heights (mm)
  outline: V2[]; // girdle outline (mm), CCW from +X
};

// ---------- outlines ----------

function rawOutline(shape: string, n = 96): V2[] {
  // unit box: x ∈ [−1, 1], y ∈ [−1, 1]; scaled to W/2 × L/2 by caller
  const pts: V2[] = [];
  const poly = (v: V2[]) => v;
  const cutRect = (c: number): V2[] => [[1, -1 + c], [1, 1 - c], [1 - c, 1], [-1 + c, 1], [-1, 1 - c], [-1, -1 + c], [-1 + c, -1], [1 - c, -1]];
  switch (shape) {
    case 'princess': return cutRect(0.06);
    case 'radiant': return cutRect(0.24);
    case 'emerald': return cutRect(0.36);
    case 'asscher': case 'octagon': return cutRect(0.586);
    case 'baguette': return cutRect(0.0001);
    case 'hexagon': return poly([[1, -0.5], [1, 0.5], [0, 1], [-1, 0.5], [-1, -0.5], [0, -1]]);
    case 'cushion':
      for (let i = 0; i < n; i++) { const t = (i / n) * 2 * Math.PI, c = Math.cos(t), s = Math.sin(t); pts.push([Math.sign(c) * Math.abs(c) ** 0.5, Math.sign(s) * Math.abs(s) ** 0.5]); }
      return pts;
    case 'heart': {
      const raw: V2[] = [];
      for (let i = 0; i < n; i++) {
        const t = (i / n) * 2 * Math.PI - Math.PI / 2;
        raw.push([16 * Math.sin(t) ** 3, 13 * Math.cos(t) - 5 * Math.cos(2 * t) - 2 * Math.cos(3 * t) - Math.cos(4 * t)]);
      }
      return fitBox(raw);
    }
    case 'trillion': {
      const v: V2[] = [0, 1, 2].map((k) => { const a = (90 + 120 * k) * DEG; return [Math.cos(a), Math.sin(a)] as V2; });
      for (let k = 0; k < 3; k++) {
        const a = v[k], b = v[(k + 1) % 3], m = 16;
        for (let i = 0; i < m; i++) {
          const t = i / m, bulge = 0.16 * Math.sin(Math.PI * t);
          const x = a[0] + (b[0] - a[0]) * t, y = a[1] + (b[1] - a[1]) * t, r = Math.hypot(x, y);
          pts.push([(x / r) * (r + bulge), (y / r) * (r + bulge)]);
        }
      }
      return fitBox(pts.reverse()).reverse();
    }
    case 'halfmoon':
      for (let i = 0; i <= n / 2; i++) { const t = (i / (n / 2)) * Math.PI; pts.push([Math.cos(t), -1 + 2 * Math.sin(t)]); }
      return pts.map(([x, y]) => [-x, y] as V2).reverse();
    default: // round, oval
      for (let i = 0; i < n; i++) { const t = (i / n) * 2 * Math.PI; pts.push([Math.cos(t), Math.sin(t)]); }
      return pts;
  }
}
function fitBox(p: V2[]): V2[] {
  const xs = p.map((q) => q[0]), ys = p.map((q) => q[1]);
  const cx = (Math.max(...xs) + Math.min(...xs)) / 2, cy = (Math.max(...ys) + Math.min(...ys)) / 2;
  const sx = (Math.max(...xs) - Math.min(...xs)) / 2, sy = (Math.max(...ys) - Math.min(...ys)) / 2;
  return p.map(([x, y]) => [(x - cx) / sx, (y - cy) / sy] as V2);
}
export function outline(shape: string, L: number, Wd: number, n = 96): V2[] {
  const a = Wd / 2, b = L / 2, pts: V2[] = [];
  if (shape === 'marquise') {
    // two circular arcs meeting in points at ±Y
    const R = (a * a + b * b) / (2 * a), th = Math.asin(Math.min(1, b / R)), m = n / 2;
    for (let i = 0; i < m; i++) { const t = -th + (2 * th * i) / m; pts.push([a - R + R * Math.cos(t), R * Math.sin(t)]); }
    for (let i = 0; i < m; i++) { const t = -th + (2 * th * i) / m; pts.push([-(a - R + R * Math.cos(t)), -R * Math.sin(t)]); }
    return pts;
  }
  if (shape === 'pear') {
    // round end (radius = half width) at −Y, point at +Y; cosine flank keeps it convex and tangent
    const yc = -b + Math.min(a, b), m = n / 2;
    const half = (y: number) => y <= yc ? Math.sqrt(Math.max(0, a * a - (y - yc) ** 2)) : a * Math.cos((Math.PI / 2) * (y - yc) / (b - yc));
    for (let i = 0; i <= m; i++) { const y = -b + (2 * b * i) / m; pts.push([half(y), y]); }
    for (let i = m - 1; i > 0; i--) { const y = -b + (2 * b * i) / m; pts.push([-half(y), y]); }
    return pts;
  }
  return rawOutline(shape, n).map(([x, y]) => [x * a, y * b] as V2);
}
/** Distance from origin to the outline along direction φ (outline must be star-shaped about origin). */
function rayRadius(o: V2[], phi: number) {
  const dx = Math.cos(phi), dy = Math.sin(phi);
  let best = 0;
  for (let i = 0; i < o.length; i++) {
    const a = o[i], b = o[(i + 1) % o.length];
    const ex = b[0] - a[0], ey = b[1] - a[1];
    const den = dx * ey - dy * ex;
    if (Math.abs(den) < 1e-12) continue;
    const t = (a[0] * ey - a[1] * ex) / den, s = (a[0] * dy - a[1] * dx) / den;
    if (t > 0 && s >= -1e-9 && s <= 1 + 1e-9) best = Math.max(best, t);
  }
  return best;
}

// ---------- round brilliant from facet planes (unit girdle radius) ----------
// Ideal-cut angles: crown 34.5°, pavilion 40.75°, star 22°, upper girdle 40.5°, lower girdle 41.8°,
// table ≈ 56%, girdle 3% of diameter. Built like a gem cutter builds it: intersect half-spaces.
let brilliant: { mesh: Mesh; top: number; bottom: number; g: number } | null = null;
function unitBrilliant() {
  if (brilliant) return brilliant;
  const g = 0.06, rc = 0.575, crown = 34.5, pav = 40.75;
  const top = g / 2 + (1 - rc) * Math.tan(crown * DEG);
  const apo = rc * Math.cos(22.5 * DEG);
  let m = W.Manifold.cylinder(4, 1.0005, 1.0005, 128, true);
  const cut = (n: V3, through: V3) => { m = m.trimByPlane([-n[0], -n[1], -n[2]], -(n[0] * through[0] + n[1] * through[1] + n[2] * through[2])); };
  const facet = (azDeg: number, angDeg: number, up: boolean, through: V3) => {
    const a = azDeg * DEG, s = Math.sin(angDeg * DEG), c = Math.cos(angDeg * DEG);
    cut([s * Math.cos(a), s * Math.sin(a), up ? c : -c], through);
  };
  const rim = (azDeg: number, z: number): V3 => [Math.cos(azDeg * DEG), Math.sin(azDeg * DEG), z];
  cut([0, 0, 1], [0, 0, top]); // table
  for (let k = 0; k < 8; k++) {
    const az = k * 45;
    facet(az, crown, true, rim(az, g / 2)); // bezel (kite)
    facet(az + 22.5, 22, true, [apo * Math.cos((az + 22.5) * DEG), apo * Math.sin((az + 22.5) * DEG), top]); // star
    facet(az, pav, false, rim(az, -g / 2)); // pavilion main
  }
  for (let k = 0; k < 16; k++) {
    const az = k * 22.5 + 11.25;
    facet(az, 40.5, true, rim(az, g / 2)); // upper girdle
    facet(az, 41.8, false, rim(az, -g / 2)); // lower girdle
  }
  const bottom = -g / 2 - Math.tan(pav * DEG);
  brilliant = { mesh: fromMan(m), top, bottom, g };
  return brilliant;
}

// ---------- templates ----------

const cache = new Map<string, GemTemplate>();
export const specKey = (s: GemSpec) => `${s.cut}|${s.shape}|${s.L.toFixed(3)}|${s.W.toFixed(3)}|${s.depth.toFixed(2)}|${s.stone}`;

export function gemTemplate(spec: GemSpec): GemTemplate {
  const key = specKey(spec);
  const hit = cache.get(key);
  if (hit) return hit;
  const ol = outline(spec.shape, spec.L, spec.W);
  const D = (spec.depth / 100) * spec.W;
  let mesh: Mesh, girdle: number, crown: number, pav: number;

  if (spec.cut === 'pearl') {
    mesh = fromMan(W.Manifold.sphere(spec.W / 2, 64));
    girdle = 0; crown = spec.W / 2; pav = spec.W / 2;
  } else if (spec.cut === 'cabochon') {
    const pts: V3[] = [];
    for (let k = 0; k <= 10; k++) {
      const t = (k / 10) * (Math.PI / 2), s = Math.cos(t), z = Math.max(1e-3, D * Math.sin(t));
      for (const [x, y] of ol) pts.push([x * s, y * s, k === 10 ? D : z]);
    }
    for (const [x, y] of ol) pts.push([x, y, 0]);
    mesh = hullMesh(pts);
    girdle = 0; crown = D; pav = 0;
  } else if (GEM_SHAPES[spec.shape]?.family === 'step') {
    girdle = 0.02 * spec.W; crown = (D - girdle) * 0.3; pav = D - girdle - crown;
    const ring = (kx: number, ky: number, z: number) => ol.map(([x, y]) => [x * kx, y * ky, z] as V3);
    const long = spec.L >= spec.W;
    mesh = hullMesh([
      ...ring(0.72, 0.72, girdle / 2 + crown), ...ring(0.84, 0.84, girdle / 2 + crown * 0.66), ...ring(0.93, 0.93, girdle / 2 + crown * 0.33),
      ...ring(1, 1, girdle / 2), ...ring(1, 1, -girdle / 2),
      ...ring(0.82, 0.82, -girdle / 2 - pav * 0.34), ...ring(0.58, 0.58, -girdle / 2 - pav * 0.68),
      ...ring(long ? 0.04 : 0.3, long ? 0.3 : 0.04, -girdle / 2 - pav),
    ]);
  } else {
    const b = unitBrilliant();
    const zs = D / (b.top - b.bottom);
    const pos = new Float32Array(b.mesh.pos.length);
    for (let i = 0; i < pos.length; i += 3) {
      const x = b.mesh.pos[i], y = b.mesh.pos[i + 1], rho = Math.hypot(x, y);
      const r = rho < 1e-9 ? 0 : rayRadius(ol, Math.atan2(y, x));
      pos[i] = x * r; pos[i + 1] = y * r; pos[i + 2] = b.mesh.pos[i + 2] * zs;
    }
    mesh = { pos, tri: b.mesh.tri };
    girdle = b.g * zs; crown = (b.top - b.g / 2) * zs; pav = (-b.bottom - b.g / 2) * zs;
  }
  const volume = meshVolume(mesh);
  const t: GemTemplate = { key, mesh, volume, carat: (volume / 1000) * (STONES[spec.stone]?.density ?? 3.52) / 0.2, girdle, crown, pav, outline: ol };
  cache.set(key, t);
  return t;
}

/**
 * Seat cutter in the gem's local frame.
 * 'open': straight wall up from the girdle (stone drops in from above): pavé, flush, channel.
 * 'hug':  follows the crown so prong tips can lean over the stone: heads, halos.
 */
const cutCache = new Map<string, Mesh>();
export function gemCutter(spec: GemSpec, style: 'open' | 'hug', up = 3, hole = 1.5, clear = 1.03): Mesh {
  const key = `${specKey(spec)}|${style}|${up}|${hole}|${clear}`;
  const hit = cutCache.get(key);
  if (hit) return hit;
  const t = gemTemplate(spec);
  const ring = (k: number, z: number) => t.outline.map(([x, y]) => [x * k * clear, y * k * clear, z] as V3);
  const gz = t.girdle / 2;
  let body: any;
  if (style === 'open') {
    body = W.Manifold.hull([...ring(1, up), ...ring(1, -gz), ...ring(0.32, -gz - t.pav * 0.92)]);
  } else {
    const pts: V3[] = [];
    for (let i = 0; i < t.mesh.pos.length; i += 3) pts.push([t.mesh.pos[i] * clear, t.mesh.pos[i + 1] * clear, t.mesh.pos[i + 2] * (t.mesh.pos[i + 2] > 0 ? 1.03 : 1)]);
    body = W.Manifold.hull([...pts, ...ring(0.32, -gz - t.pav * 0.92)]);
  }
  if (hole > 0 && t.pav > 0) body = body.add(W.Manifold.hull([...ring(0.42, -gz - t.pav * 0.5), ...ring(0.42, -gz - t.pav - hole)]));
  const mesh = fromMan(body);
  cutCache.set(key, mesh);
  return mesh;
}
export { toMan };
