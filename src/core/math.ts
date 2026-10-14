// Vector + curve kernel. World: Z up, millimetres (same as Rhino / Matrix).

export type V2 = [number, number];
export type V3 = [number, number, number];

export const add = (a: V3, b: V3): V3 => [a[0] + b[0], a[1] + b[1], a[2] + b[2]];
export const sub = (a: V3, b: V3): V3 => [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
export const mul = (a: V3, s: number): V3 => [a[0] * s, a[1] * s, a[2] * s];
export const dot = (a: V3, b: V3) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
export const cross = (a: V3, b: V3): V3 => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
export const len = (a: V3) => Math.hypot(a[0], a[1], a[2]);
export const norm = (a: V3): V3 => { const l = len(a) || 1; return [a[0] / l, a[1] / l, a[2] / l]; };
export const lerp = (a: number, b: number, t: number) => a + (b - a) * t;
export const smooth = (t: number) => t * t * (3 - 2 * t);
export const DEG = Math.PI / 180;

/** Orthonormal frame: x, y, z axes + origin. Column-major 4×4 for three.js via toMat(). */
export type Frame = { o: V3; x: V3; y: V3; z: V3 };
export const applyFrame = (f: Frame, p: V3): V3 => [
  f.o[0] + f.x[0] * p[0] + f.y[0] * p[1] + f.z[0] * p[2],
  f.o[1] + f.x[1] * p[0] + f.y[1] * p[1] + f.z[1] * p[2],
  f.o[2] + f.x[2] * p[0] + f.y[2] * p[1] + f.z[2] * p[2],
];
export const toMat = (f: Frame) => [f.x[0], f.x[1], f.x[2], 0, f.y[0], f.y[1], f.y[2], 0, f.z[0], f.z[1], f.z[2], 0, f.o[0], f.o[1], f.o[2], 1];
export function transformPositions(pos: Float32Array, f: Frame): Float32Array {
  const out = new Float32Array(pos.length);
  for (let i = 0; i < pos.length; i += 3) {
    const p = applyFrame(f, [pos[i], pos[i + 1], pos[i + 2]]);
    out[i] = p[0]; out[i + 1] = p[1]; out[i + 2] = p[2];
  }
  return out;
}
/** Rotate a frame about its own z axis. */
export function spin(f: Frame, deg: number): Frame {
  const c = Math.cos(deg * DEG), s = Math.sin(deg * DEG);
  return { o: f.o, x: add(mul(f.x, c), mul(f.y, s)), y: add(mul(f.x, -s), mul(f.y, c)), z: f.z };
}

/**
 * Dense polyline curve with arc-length parameter u ∈ [0, 1].
 * Exact-enough for jewellery (512 samples on a 17 mm circle ≈ 0.0002 mm chord error);
 * swap the sampler for true NURBS when STEP export needs it.
 */
export class Curve {
  pts: V3[];
  closed: boolean;
  normal: V3 | null; // plane normal for planar curves (frames use it)
  cum: number[];
  length: number;

  constructor(pts: V3[], closed: boolean, normal: V3 | null = null) {
    this.pts = pts; this.closed = closed; this.normal = normal;
    this.cum = [0];
    const n = closed ? pts.length : pts.length - 1;
    for (let i = 0; i < n; i++) this.cum.push(this.cum[i] + len(sub(pts[(i + 1) % pts.length], pts[i])));
    this.length = this.cum[this.cum.length - 1];
  }

  private seg(u: number): [number, number] {
    u = this.closed ? ((u % 1) + 1) % 1 : Math.min(1, Math.max(0, u));
    const s = u * this.length;
    let lo = 0, hi = this.cum.length - 1;
    while (hi - lo > 1) { const m = (lo + hi) >> 1; if (this.cum[m] <= s) lo = m; else hi = m; }
    const d = this.cum[lo + 1] - this.cum[lo] || 1;
    return [lo, (s - this.cum[lo]) / d];
  }
  at(u: number): V3 {
    const [i, t] = this.seg(u);
    const a = this.pts[i], b = this.pts[(i + 1) % this.pts.length];
    return [lerp(a[0], b[0], t), lerp(a[1], b[1], t), lerp(a[2], b[2], t)];
  }
  tangent(u: number): V3 {
    const e = 0.5 / this.pts.length;
    return norm(sub(this.at(u + e), this.at(u - e)));
  }
  /** Frame on a planar curve: x = tangent, y = plane normal, z = outward (x × y). */
  frame(u: number): Frame {
    const t = this.tangent(u);
    const b = this.normal ?? [0, 1, 0];
    return { o: this.at(u), x: t, y: b, z: norm(cross(t, b)) };
  }
  /** Line-segment pairs for drawing. */
  lines(): number[] {
    const out: number[] = [];
    const n = this.closed ? this.pts.length : this.pts.length - 1;
    for (let i = 0; i < n; i++) out.push(...this.pts[i], ...this.pts[(i + 1) % this.pts.length]);
    return out;
  }
}

/** Circle starting at `start` direction, travelling toward normal × start. */
export function circle(center: V3, r: number, normal: V3, start: V3, seg = 512): Curve {
  const t0 = cross(normal, start);
  const pts: V3[] = [];
  for (let i = 0; i < seg; i++) {
    const a = (i / seg) * Math.PI * 2;
    pts.push(add(center, add(mul(start, r * Math.cos(a)), mul(t0, r * Math.sin(a)))));
  }
  return new Curve(pts, true, normal);
}

/** Resample a closed 2D polygon to n points evenly by arc length, starting at its first vertex. */
export function resample2(poly: V2[], n: number): V2[] {
  const cum = [0];
  for (let i = 0; i < poly.length; i++) {
    const a = poly[i], b = poly[(i + 1) % poly.length];
    cum.push(cum[i] + Math.hypot(b[0] - a[0], b[1] - a[1]));
  }
  const L = cum[poly.length];
  const out: V2[] = [];
  let j = 0;
  for (let k = 0; k < n; k++) {
    const s = (k / n) * L;
    while (cum[j + 1] < s) j++;
    const t = (s - cum[j]) / (cum[j + 1] - cum[j] || 1);
    const a = poly[j], b = poly[(j + 1) % poly.length];
    out.push([lerp(a[0], b[0], t), lerp(a[1], b[1], t)]);
  }
  return out;
}

/** Signed area of a 2D polygon (CCW > 0). */
export const area2 = (p: V2[]) => p.reduce((s, a, i) => { const b = p[(i + 1) % p.length]; return s + a[0] * b[1] - b[0] * a[1]; }, 0) / 2;
