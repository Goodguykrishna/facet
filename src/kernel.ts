// Facet geometry kernel: parametric jewellery builders on top of Manifold.
// Units: millimetres. Ring finger axis = Z, top of ring = +Y.
// Plain type-strippable TS so `node src/kernel.test.ts` runs it directly.

import { garbageCollectManifold, cleanup } from 'manifold-3d/lib/garbage-collector.js';

let W: any; // manifold wasm toplevel

export function initKernel(wasm: any) {
  wasm.setup();
  W = garbageCollectManifold(wasm);
}

// ---------- reference data ----------

// g/cm³. Alloy densities vary by mix; these are common trade values.
export const METALS: Record<string, { label: string; density: number; color: number }> = {
  au24: { label: '24K Gold', density: 19.32, color: 0xf2c14e },
  au22: { label: '22K Gold', density: 17.8, color: 0xf0bf55 },
  au18y: { label: '18K Yellow', density: 15.5, color: 0xe8c068 },
  au18w: { label: '18K White', density: 15.9, color: 0xdcdcd8 },
  au18r: { label: '18K Rose', density: 15.1, color: 0xe7a98b },
  au14y: { label: '14K Yellow', density: 13.1, color: 0xe5c177 },
  au14w: { label: '14K White', density: 12.6, color: 0xd9d9d4 },
  au10y: { label: '10K Yellow', density: 11.6, color: 0xdfc07f },
  au9y: { label: '9K Yellow', density: 11.2, color: 0xdcc085 },
  pt950: { label: 'Platinum 950', density: 20.1, color: 0xd5d7da },
  pd950: { label: 'Palladium 950', density: 11.0, color: 0xcfd0d0 },
  ag925: { label: 'Silver 925', density: 10.36, color: 0xe4e6e8 },
};

// density g/cm³, refractive index, dispersion (B–G), body colour
export const STONES: Record<string, { label: string; density: number; ior: number; disp: number; color: number }> = {
  diamond: { label: 'Diamond', density: 3.52, ior: 2.417, disp: 0.044, color: 0xffffff },
  moissanite: { label: 'Moissanite', density: 3.21, ior: 2.65, disp: 0.104, color: 0xffffff },
  ruby: { label: 'Ruby', density: 4.0, ior: 1.77, disp: 0.018, color: 0xd0103a },
  sapphire: { label: 'Blue Sapphire', density: 4.0, ior: 1.77, disp: 0.018, color: 0x1f4fbf },
  emerald: { label: 'Emerald', density: 2.72, ior: 1.58, disp: 0.014, color: 0x1f9e5a },
  amethyst: { label: 'Amethyst', density: 2.65, ior: 1.55, disp: 0.013, color: 0x8a4fc4 },
  cz: { label: 'Cubic Zirconia', density: 5.7, ior: 2.15, disp: 0.06, color: 0xffffff },
};

// Ring size → inner diameter (mm).
export const SIZE_SYSTEMS: Record<string, { label: string; toDiameter: (s: number) => number }> = {
  us: { label: 'US / Canada', toDiameter: (s) => 11.63 + 0.8128 * s },
  // ISO 8653: size = inner circumference in mm
  eu: { label: 'EU / ISO', toDiameter: (s) => s / Math.PI },
  // ponytail: linear fit of common Indian chart (size 1 ≈ 41.0 mm circ); replace with a full lookup table before production
  in: { label: 'India', toDiameter: (s) => (40.0 + s * 1.0) / Math.PI },
  // Japan size ≈ circumference − 37 mm (common chart fit)
  jp: { label: 'Japan', toDiameter: (s) => (s + 37) / Math.PI },
};

// ---------- builder definitions (drive the Properties panel) ----------

export type ParamDef =
  | { key: string; label: string; kind: 'number'; min: number; max: number; step: number; unit?: string }
  | { key: string; label: string; kind: 'enum'; options: Record<string, string> }
  | { key: string; label: string; kind: 'ref'; refType: string };

const opts = (o: Record<string, { label: string }>) => Object.fromEntries(Object.entries(o).map(([k, v]) => [k, v.label]));

export const BUILDERS: Record<string, { label: string; params: ParamDef[]; defaults: Record<string, any> }> = {
  shank: {
    label: 'Ring Shank',
    params: [
      { key: 'sizeSystem', label: 'Size system', kind: 'enum', options: opts(SIZE_SYSTEMS) },
      { key: 'size', label: 'Size', kind: 'number', min: 0, max: 80, step: 0.25 },
      { key: 'profile', label: 'Profile', kind: 'enum', options: { comfort: 'Comfort fit', d: 'D shape', flat: 'Flat', knife: 'Knife edge' } },
      { key: 'topWidth', label: 'Top width', kind: 'number', min: 0.8, max: 20, step: 0.1, unit: 'mm' },
      { key: 'bottomWidth', label: 'Bottom width', kind: 'number', min: 0.8, max: 20, step: 0.1, unit: 'mm' },
      { key: 'topThick', label: 'Top thickness', kind: 'number', min: 0.6, max: 8, step: 0.05, unit: 'mm' },
      { key: 'bottomThick', label: 'Bottom thickness', kind: 'number', min: 0.6, max: 8, step: 0.05, unit: 'mm' },
      { key: 'metal', label: 'Metal', kind: 'enum', options: opts(METALS) },
    ],
    defaults: { sizeSystem: 'us', size: 6.5, profile: 'comfort', topWidth: 2.6, bottomWidth: 2.0, topThick: 1.9, bottomThick: 1.5, metal: 'au18y' },
  },
  gem: {
    label: 'Center Stone',
    params: [
      { key: 'host', label: 'Ring', kind: 'ref', refType: 'shank' },
      { key: 'cut', label: 'Cut', kind: 'enum', options: { round: 'Round brilliant', oval: 'Oval', princess: 'Princess', cushion: 'Cushion', emerald: 'Emerald', marquise: 'Marquise', pear: 'Pear' } },
      { key: 'stone', label: 'Stone', kind: 'enum', options: opts(STONES) },
      { key: 'length', label: 'Length', kind: 'number', min: 1, max: 25, step: 0.05, unit: 'mm' },
      { key: 'ratio', label: 'L/W ratio', kind: 'number', min: 1, max: 2.5, step: 0.01 },
      { key: 'height', label: 'Setting height', kind: 'number', min: 0.5, max: 12, step: 0.1, unit: 'mm' },
      { key: 'rotation', label: 'Rotation', kind: 'number', min: 0, max: 180, step: 1, unit: '°' },
    ],
    defaults: { host: '', cut: 'round', stone: 'diamond', length: 6.5, ratio: 1, height: 3.2, rotation: 0 },
  },
  head: {
    label: 'Prong Head',
    params: [
      { key: 'gem', label: 'Stone', kind: 'ref', refType: 'gem' },
      { key: 'prongs', label: 'Prongs', kind: 'number', min: 3, max: 8, step: 1 },
      { key: 'prongDia', label: 'Prong Ø', kind: 'number', min: 0.4, max: 2, step: 0.05, unit: 'mm' },
      { key: 'tipDia', label: 'Tip Ø', kind: 'number', min: 0.4, max: 2, step: 0.05, unit: 'mm' },
      { key: 'overhang', label: 'Tip over crown', kind: 'number', min: 0, max: 1.5, step: 0.05, unit: 'mm' },
      { key: 'basket', label: 'Basket taper', kind: 'number', min: 0, max: 0.9, step: 0.05 },
      { key: 'rails', label: 'Gallery rails', kind: 'number', min: 0, max: 2, step: 1 },
      { key: 'offset', label: 'Prong offset', kind: 'number', min: 0, max: 90, step: 1, unit: '°' },
      { key: 'metal', label: 'Metal', kind: 'enum', options: opts(METALS) },
    ],
    defaults: { gem: '', prongs: 4, prongDia: 0.95, tipDia: 1.0, overhang: 0.45, basket: 0.45, rails: 1, offset: 45, metal: 'au18w' },
  },
  pave: {
    label: 'Pavé Band',
    params: [
      { key: 'host', label: 'Ring', kind: 'ref', refType: 'shank' },
      { key: 'stone', label: 'Stone', kind: 'enum', options: opts(STONES) },
      { key: 'size', label: 'Stone Ø', kind: 'number', min: 0.7, max: 4, step: 0.05, unit: 'mm' },
      { key: 'gap', label: 'Gap', kind: 'number', min: 0.05, max: 1, step: 0.01, unit: 'mm' },
      { key: 'rows', label: 'Rows', kind: 'number', min: 1, max: 8, step: 1 },
      { key: 'startAngle', label: 'Start from top', kind: 'number', min: 0, max: 170, step: 1, unit: '°' },
      { key: 'span', label: 'Span each side', kind: 'number', min: 5, max: 180, step: 1, unit: '°' },
      { key: 'beads', label: 'Bead Ø', kind: 'number', min: 0, max: 1, step: 0.05, unit: 'mm' },
    ],
    defaults: { host: '', stone: 'diamond', size: 1.3, gap: 0.15, rows: 1, startAngle: 22, span: 60, beads: 0.45 },
  },
};

export type Node = { id: string; type: string; name: string; visible: boolean; params: Record<string, any> };

// ---------- geometry helpers ----------

const lerp = (a: number, b: number, t: number) => a + (b - a) * t;
const DEG = Math.PI / 180;

// Closed profile in (r, z): r = radial offset from inner surface (0..t), z across width (-w/2..w/2). CCW.
function profile2d(kind: string, w: number, t: number, n = 10): [number, number][] {
  const pts: [number, number][] = [];
  const hw = w / 2;
  const arc = (cx: number, cz: number, rx: number, rz: number, a0: number, a1: number) => {
    for (let i = 0; i <= n; i++) {
      const a = lerp(a0, a1, i / n);
      pts.push([cx + rx * Math.cos(a), cz + rz * Math.sin(a)]);
    }
  };
  if (kind === 'flat') {
    const e = Math.min(0.12, t * 0.1, hw * 0.2); // small break edge
    pts.push([0, -hw + e], [e, -hw], [t - e, -hw], [t, -hw + e], [t, hw - e], [t - e, hw], [e, hw], [0, hw - e]);
  } else if (kind === 'd') {
    // flat inside, elliptical outside
    arc(t * 0.35, 0, t * 0.65, hw, -Math.PI / 2, Math.PI / 2);
    pts.push([0, hw], [0, -hw]);
  } else if (kind === 'knife') {
    pts.push([0, -hw], [t * 0.45, -hw], [t, 0], [t * 0.45, hw], [0, hw]);
  } else {
    // comfort: gentle dome inside and out
    const inner = t * 0.18;
    arc(inner, 0, t - inner, hw, -Math.PI / 2, Math.PI / 2); // outer dome
    arc(inner, 0, inner, hw, Math.PI / 2, (3 * Math.PI) / 2); // inner dome
  }
  return pts;
}

// Sweep a varying profile around the Z axis (closed loop) → Manifold.
// sample(phi) returns {w, t} for angle phi (radians, 0 = +X, π/2 = top).
function sweepRing(rIn: number, kind: string, sample: (phi: number) => { w: number; t: number }, seg = 192) {
  const base = profile2d(kind, 1, 1);
  const m = base.length;
  const pos = new Float32Array(seg * m * 3);
  for (let i = 0; i < seg; i++) {
    const phi = (i / seg) * Math.PI * 2;
    const { w, t } = sample(phi);
    const c = Math.cos(phi), s = Math.sin(phi);
    for (let j = 0; j < m; j++) {
      const r = rIn + base[j][0] * t;
      const z = base[j][1] * w;
      const k = (i * m + j) * 3;
      pos[k] = r * c; pos[k + 1] = r * s; pos[k + 2] = z;
    }
  }
  const tri: number[] = [];
  for (let i = 0; i < seg; i++) {
    const i2 = (i + 1) % seg;
    for (let j = 0; j < m; j++) {
      const j2 = (j + 1) % m;
      const a = i * m + j, b = i * m + j2, c = i2 * m + j, d = i2 * m + j2;
      tri.push(a, c, b, b, c, d);
    }
  }
  let man = W.Manifold.ofMesh(new W.Mesh({ numProp: 3, vertProperties: pos, triVerts: new Uint32Array(tri) }));
  if (man.volume() < 0 || man.isEmpty()) {
    // winding came out inside-out: flip every triangle
    for (let q = 0; q < tri.length; q += 3) [tri[q + 1], tri[q + 2]] = [tri[q + 2], tri[q + 1]];
    man = W.Manifold.ofMesh(new W.Mesh({ numProp: 3, vertProperties: pos, triVerts: new Uint32Array(tri) }));
  }
  return man;
}

// Gem outline: unit-ish polygon (girdle) for each cut, as [x, y] points, length along X.
function outline(cut: string, L: number, ratio: number, n = 48): [number, number][] {
  const a = L / 2, b = L / 2 / ratio;
  const pts: [number, number][] = [];
  if (cut === 'princess' || cut === 'emerald') {
    const c = cut === 'emerald' ? Math.min(a, b) * 0.28 : Math.min(a, b) * 0.06; // corner cut
    pts.push([a - c, -b], [a, -b + c], [a, b - c], [a - c, b], [-a + c, b], [-a, b - c], [-a, -b + c], [-a + c, -b]);
    return pts;
  }
  for (let i = 0; i < n; i++) {
    const t = (i / n) * Math.PI * 2;
    const c = Math.cos(t), s = Math.sin(t);
    if (cut === 'cushion') {
      const p = 3.2; // superellipse
      pts.push([a * Math.sign(c) * Math.abs(c) ** (2 / p), b * Math.sign(s) * Math.abs(s) ** (2 / p)]);
    } else if (cut === 'marquise') {
      // lens = intersection of two circular arcs → pointed ends
      const R = (a * a + b * b) / (2 * b), x = a * c;
      pts.push([x, Math.sign(s) * (Math.sqrt(R * R - x * x) - (R - b))]);
    } else if (cut === 'pear') {
      const x = a * c;
      const taper = c > 0 ? Math.sqrt(Math.max(0, 1 - c)) * 1.15 : 1; // narrows toward +X tip
      pts.push([x, b * s * Math.min(1, taper)]);
    } else {
      pts.push([a * c, b * s]); // round / oval
    }
  }
  return pts;
}

// Gem solid with table up (+Z), girdle at z=0. Proportions ≈ ideal round brilliant.
function gemSolid(cut: string, L: number, ratio: number, seg = 48) {
  const ol = outline(cut, L, ratio, seg);
  const scale = (k: number, z: number) => ol.map(([x, y]) => [x * k, y * k, z] as [number, number, number]);
  const step = cut === 'emerald';
  const crown = L * (step ? 0.12 : 0.162), girdle = L * 0.03, pav = L * (step ? 0.42 : 0.431);
  const pts = [
    ...scale(step ? 0.72 : 0.57, girdle / 2 + crown), // table
    ...scale(0.86, girdle / 2 + crown * 0.45),         // crown break
    ...scale(1, girdle / 2),
    ...scale(1, -girdle / 2),
    ...scale(step ? 0.55 : 0.5, -girdle / 2 - pav * 0.55),
  ];
  const culet: [number, number, number][] = step
    ? scale(0.12, -girdle / 2 - pav)
    : [[0, 0, -girdle / 2 - pav]];
  return { solid: W.Manifold.hull([...pts, ...culet]), crown, girdle, pav };
}

// Seat cutter matching a gem: clearance above girdle, pavilion cone, hole through.
function gemCutter(cut: string, L: number, ratio: number, clear = 1.04, up = 12, hole = 6, seg = 48) {
  const ol = outline(cut, L, ratio, seg);
  const g = gemSolid(cut, L, ratio, seg);
  const ring = (k: number, z: number) => ol.map(([x, y]) => [x * k * clear, y * k * clear, z] as [number, number, number]);
  const body = W.Manifold.hull([...ring(1, up), ...ring(1, -g.girdle / 2), ...ring(0.32, -g.girdle / 2 - g.pav * 0.95)]);
  const bore = W.Manifold.hull([...ring(0.42, -g.girdle / 2 - g.pav * 0.5), ...ring(0.42, -g.girdle / 2 - g.pav - hole)]);
  return body.add(bore);
}

const gemTableUpToY = (m: any) => m.rotate([-90, 0, 0]); // +Z → +Y

// Ring placement: local solid (table +Z) → table along +Y at height `lift`, offset z, then turned theta (rad) about Z.
type Place = { theta: number; lift: number; z: number };

// Copy one mesh to many placements in plain JS. Manifold's rotate is ~1 ms per call;
// this is ~100× faster and is what makes 500+ stone pavé interactive.
function instance(man: any, places: Place[]) {
  const m = man.getMesh(), np = m.numProp, nv = m.vertProperties.length / np, src = m.vertProperties;
  const pos = new Float32Array(places.length * nv * 3);
  const tri = new Uint32Array(places.length * m.triVerts.length);
  places.forEach((pl, i) => {
    const c = Math.cos(pl.theta), s = Math.sin(pl.theta), o = i * nv * 3;
    for (let v = 0; v < nv; v++) {
      const x = src[v * np], y = src[v * np + 2] + pl.lift, z = -src[v * np + 1] + pl.z; // Rx(-90) then lift
      pos[o + v * 3] = x * c - y * s; pos[o + v * 3 + 1] = x * s + y * c; pos[o + v * 3 + 2] = z;
    }
    const to = i * m.triVerts.length;
    for (let k = 0; k < m.triVerts.length; k++) tri[to + k] = m.triVerts[k] + i * nv;
  });
  return { pos, tri };
}

// Batch placements into as few Manifolds as possible. Copies inside one batch must not overlap,
// so when neighbours could touch we split into a checkerboard (key = placement parity).
function instanceSolids(man: any, places: (Place & { key: number })[], mayOverlap: boolean) {
  const groups = mayOverlap ? [0, 1] : [-1];
  return groups.map((g) => places.filter((p) => g < 0 || p.key % 2 === g)).filter((ps) => ps.length).map((ps) => {
    const { pos, tri } = instance(man, ps);
    return W.Manifold.ofMesh(new W.Mesh({ numProp: 3, vertProperties: pos, triVerts: tri }));
  });
}

// ---------- evaluation ----------

export type Part = {
  nodeId: string;
  role: 'metal' | 'gem';
  material: string; // metal key or stone key
  positions: Float32Array;
  indices: Uint32Array;
  volume: number; // mm³
  weight: number; // grams (metal) or carats (gem)
  count?: number; // stones in a pavé part
};

export type Stats = { metalGrams: number; stones: number; carats: number; tris: number; ms: number; errors: string[] };

function shankGeometry(p: any) {
  const rIn = SIZE_SYSTEMS[p.sizeSystem].toDiameter(p.size) / 2;
  const sample = (phi: number) => {
    const s = (1 + Math.sin(phi)) / 2; // 1 at top, 0 at bottom
    const e = s * s * (3 - 2 * s);     // smoothstep for a nicer taper
    return { w: lerp(p.bottomWidth, p.topWidth, e), t: lerp(p.bottomThick, p.topThick, e) };
  };
  return { rIn, rTop: rIn + p.topThick, sample, solid: sweepRing(rIn, p.profile, sample) };
}

function toPart(nodeId: string, role: Part['role'], material: string, man: any, density: number): Part {
  const mesh = man.getMesh();
  const n = mesh.numProp;
  const positions = new Float32Array((mesh.vertProperties.length / n) * 3);
  for (let i = 0, j = 0; i < mesh.vertProperties.length; i += n, j += 3) {
    positions[j] = mesh.vertProperties[i]; positions[j + 1] = mesh.vertProperties[i + 1]; positions[j + 2] = mesh.vertProperties[i + 2];
  }
  const volume = man.volume();
  const grams = (volume / 1000) * density;
  return { nodeId, role, material, positions, indices: new Uint32Array(mesh.triVerts), volume, weight: role === 'gem' ? grams / 0.2 : grams };
}

export function evaluate(nodes: Node[]): { parts: Part[]; stats: Stats } {
  const t0 = performance.now();
  const parts: Part[] = [];
  const errors: string[] = [];
  const byId = new Map(nodes.map((n) => [n.id, n]));
  const shanks = new Map<string, any>();
  const cutters = new Map<string, any[]>(); // shank id → cutters
  const gems = new Map<string, any>();       // gem node id → placement info
  const addCut = (id: string, c: any) => (cutters.get(id) ?? cutters.set(id, []).get(id)!).push(c);

  try {
    for (const n of nodes) if (n.type === 'shank') shanks.set(n.id, shankGeometry(n.params));

    // center stones
    for (const n of nodes) {
      if (n.type !== 'gem') continue;
      const p = n.params, sh = shanks.get(p.host);
      if (!sh) { errors.push(`${n.name}: pick a ring`); continue; }
      const g = gemSolid(p.cut, p.length, p.ratio);
      const y = sh.rTop + p.height + g.pav + g.girdle / 2; // girdle height above ring centre
      const place = (m: any) => gemTableUpToY(m.rotate([0, 0, p.rotation])).translate([0, y, 0]);
      gems.set(n.id, { n, g, y, place });
      if (n.visible) parts.push(toPart(n.id, 'gem', p.stone, place(g.solid), STONES[p.stone].density));
    }

    // prong heads
    for (const n of nodes) {
      if (n.type !== 'head') continue;
      const p = n.params, gi = gems.get(p.gem);
      if (!gi) { errors.push(`${n.name}: pick a stone`); continue; }
      const sh = shanks.get(gi.n.params.host);
      const gp = gi.n.params;
      const ol = outline(gp.cut, gp.length, gp.ratio);
      const rTop = p.prongDia / 2, rTip = p.tipDia / 2;
      const yTip = gi.y + gi.g.girdle / 2 + gi.g.crown * 0.35 + p.overhang * 0.3;
      const yBase = sh.rTop - 0.6; // sink into shank so they fuse
      const pieces: any[] = [], bottoms: any[] = [];
      for (let k = 0; k < p.prongs; k++) {
        const a = (k / p.prongs) * 360 + p.offset + gp.rotation;
        // point on girdle outline in this direction
        const dir = [Math.cos(a * DEG), Math.sin(a * DEG)];
        let best = ol[0], bestDot = -Infinity;
        for (const q of ol) { const d = (q[0] * dir[0] + q[1] * dir[1]) / Math.hypot(q[0], q[1]); if (d > bestDot) { bestDot = d; best = q; } }
        const rot = (q: number[]) => { const c = Math.cos(gp.rotation * DEG), s = Math.sin(gp.rotation * DEG); return [q[0] * c - q[1] * s, q[0] * s + q[1] * c]; };
        const [gx, gz] = rot(best);
        const gl = Math.hypot(gx, gz);
        const ux = gx / gl, uz = gz / gl;
        const tipR = gl + rTip * 0.35;            // claw overlaps girdle edge
        const baseR = gl * (1 - p.basket) + rTop * 0.5;
        const top = W.Manifold.sphere(rTip, 24).translate([ux * tipR, yTip, -uz * tipR]);
        const mid = W.Manifold.sphere(rTop, 24).translate([ux * (gl + rTop * 0.2), gi.y - gi.g.girdle, -uz * (gl + rTop * 0.2)]);
        const bot = W.Manifold.sphere(rTop, 24).translate([ux * baseR, yBase, -uz * baseR]);
        pieces.push(W.Manifold.hull([top, mid]), W.Manifold.hull([mid, bot]));
        bottoms.push(bot);
      }
      pieces.push(W.Manifold.hull(bottoms)); // base cup fuses prongs to the shank
      // gallery rails: rings following the stone outline below the girdle
      for (let r = 0; r < p.rails; r++) {
        const ry = lerp(gi.y - gi.g.pav * 0.55, yBase + 0.8, r / Math.max(1, p.rails));
        const k = 1 - p.basket * (r + 1) / (p.rails + 1);
        const ringPts = ol.map(([x, y]) => [x * k, y * k]);
        const rail = W.Manifold.union(ringPts.map((q, i) => {
          const q2 = ringPts[(i + 1) % ringPts.length];
          return W.Manifold.hull([W.Manifold.sphere(rTop * 0.6, 12).translate([q[0], 0, -q[1]]), W.Manifold.sphere(rTop * 0.6, 12).translate([q2[0], 0, -q2[1]])]);
        }));
        pieces.push(rail.rotate([0, gp.rotation, 0]).translate([0, ry, 0]));
      }
      let head = W.Manifold.union(pieces);
      const cut = gemTableUpToY(gemCutter(gp.cut, gp.length, gp.ratio, 1.0, 12, 0).rotate([0, 0, gp.rotation])).translate([0, gi.y, 0]);
      head = head.subtract(cut); // notch prongs for the stone seat
      addCut(gi.n.params.host, cut);
      if (n.visible) parts.push(toPart(n.id, 'metal', p.metal, head, METALS[p.metal].density));
    }

    // pavé: stones along the outer band, mirrored both sides
    for (const n of nodes) {
      if (n.type !== 'pave') continue;
      const p = n.params, sh = shanks.get(p.host);
      if (!sh) { errors.push(`${n.name}: pick a ring`); continue; }
      const g = gemSolid('round', p.size, 1, 32);
      const cutter = gemCutter('round', p.size, 1, 1.03, 3, 2, 16); // low-poly: hidden inside metal
      const pitch = p.size + p.gap;
      const stones: (Place & { key: number })[] = [], beads: (Place & { key: number })[] = [];
      let a = p.startAngle, step = 0, prev: { a: number; rOut: number; w: number; rows: number } | null = null;
      const end = p.startAngle + p.span;
      while (a <= end) {
        const { w, t } = sh.sample((90 - a) * DEG);
        if (p.size > w - 0.3) { errors.push(`${n.name}: stones wider than band at ${Math.round(a)}°`); break; }
        const rows = Math.max(1, Math.min(p.rows, Math.floor((w - 0.4) / pitch)));
        const rOut = sh.rIn + t;
        const lift = rOut - g.girdle / 2 - g.crown - 0.05; // table just under the metal surface
        for (const side of [1, -1]) {
          for (let row = 0; row < rows; row++) {
            stones.push({ theta: -side * a * DEG, lift, z: (row - (rows - 1) / 2) * pitch, key: step + row });
          }
          // beads: one lattice point between this column and the previous one, at each row boundary
          if (p.beads > 0 && prev) {
            const ba = (a + prev.a) / 2, br = Math.min(rOut, prev.rOut), bw = Math.min(w, prev.w), brows = Math.min(rows, prev.rows);
            for (let k = 0; k <= brows; k++) {
              const z = (k - brows / 2) * pitch;
              if (Math.abs(z) > bw / 2 - p.beads * 0.4) continue;
              beads.push({ theta: -side * ba * DEG, lift: br - p.beads * 0.15, z, key: step + k });
            }
          }
        }
        prev = { a, rOut, w, rows };
        a += (pitch / rOut) / DEG; // advance by arc length
        step++;
      }
      if (n.visible && stones.length) {
        const { pos, tri } = instance(g.solid, stones);
        const vol = g.solid.volume() * stones.length;
        parts.push({ nodeId: n.id, role: 'gem', material: p.stone, positions: pos, indices: tri, volume: vol,
          weight: (vol / 1000) * STONES[p.stone].density / 0.2, count: stones.length } as Part);
      }
      const cutR = (p.size / 2) * 1.03;
      for (const c of instanceSolids(cutter, stones, cutR * 2 >= pitch - 0.01)) addCut(p.host, c);
      if (beads.length) {
        const bead = W.Manifold.sphere(p.beads / 2, 12);
        (sh.extras ??= []).push(...instanceSolids(bead, beads, true));
      }
    }

    // finish shanks: subtract all seats, add bead extras
    for (const n of nodes) {
      if (n.type !== 'shank' || !n.visible) continue;
      const sh = shanks.get(n.id);
      let solid = sh.solid;
      const cs = cutters.get(n.id);
      for (const c of cs ?? []) solid = solid.subtract(c);
      for (const e of sh.extras ?? []) solid = solid.add(e);
      parts.push(toPart(n.id, 'metal', n.params.metal, solid, METALS[n.params.metal].density));
    }
  } catch (e: any) {
    errors.push(String(e?.message ?? e));
  } finally {
    cleanup();
  }

  const stats: Stats = { metalGrams: 0, stones: 0, carats: 0, tris: 0, ms: 0, errors };
  for (const p of parts) {
    stats.tris += p.indices.length / 3;
    if (p.role === 'metal') stats.metalGrams += p.weight;
    else { stats.carats += p.weight; stats.stones += p.count ?? 1; }
  }
  stats.ms = performance.now() - t0;
  void byId;
  return { parts, stats };
}

// Binary STL of all visible metal (and optionally gems) — units mm.
export function toSTL(parts: Part[], includeGems = false): ArrayBuffer {
  const use = parts.filter((p) => p.role === 'metal' || includeGems);
  const nTri = use.reduce((s, p) => s + p.indices.length / 3, 0);
  const buf = new ArrayBuffer(84 + nTri * 50);
  const dv = new DataView(buf);
  let o = 84;
  dv.setUint32(80, nTri, true);
  for (const p of use) {
    const P = p.positions, I = p.indices;
    for (let t = 0; t < I.length; t += 3) {
      const a = I[t] * 3, b = I[t + 1] * 3, c = I[t + 2] * 3;
      const ux = P[b] - P[a], uy = P[b + 1] - P[a + 1], uz = P[b + 2] - P[a + 2];
      const vx = P[c] - P[a], vy = P[c + 1] - P[a + 1], vz = P[c + 2] - P[a + 2];
      let nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
      const l = Math.hypot(nx, ny, nz) || 1;
      nx /= l; ny /= l; nz /= l;
      for (const v of [nx, ny, nz]) { dv.setFloat32(o, v, true); o += 4; }
      for (const k of [a, b, c]) for (let d = 0; d < 3; d++) { dv.setFloat32(o, P[k + d], true); o += 4; }
      o += 2;
    }
  }
  return buf;
}

export function defaultScene(): Node[] {
  return [
    { id: 'n1', type: 'shank', name: 'Shank', visible: true, params: { ...BUILDERS.shank.defaults } },
    { id: 'n2', type: 'gem', name: 'Center Stone', visible: true, params: { ...BUILDERS.gem.defaults, host: 'n1' } },
    { id: 'n3', type: 'head', name: 'Head', visible: true, params: { ...BUILDERS.head.defaults, gem: 'n2' } },
    { id: 'n4', type: 'pave', name: 'Pavé', visible: true, params: { ...BUILDERS.pave.defaults, host: 'n1' } },
  ];
}
