// Reference data: ring sizes, metals, stones, profiles, gem shapes.
import type { V2 } from './math.ts';

// ---------- ring sizes ----------
// Each system maps a size number to inner circumference (mm).
// Sources: US formula (d = 0.8128 s + 11.63), BS 6820 (UK C = 40 mm, 1.25 mm per letter),
// ISO 8653 (size = circumference), DE (size = diameter), CH/IT/ES (C − 40).
// India/Japan/China/HK have no published formula: these use the consensus jeweller charts
// (India & JP ≈ C − 40 within ±0.3 mm). Verify against the client's own gauge for these regions.
const UK = 'A B C D E F G H I J K L M N O P Q R S T U V W X Y Z'.split(' ');
export type SizeSystem = { label: string; toCirc: (s: number) => number; fromCirc: (c: number) => number; min: number; max: number; step: number; fmt?: (s: number) => string };
export const SIZES: Record<string, SizeSystem> = {
  us: { label: 'US / Canada', toCirc: (s) => Math.PI * (0.8128 * s + 11.63), fromCirc: (c) => (c / Math.PI - 11.63) / 0.8128, min: 0, max: 16, step: 0.25 },
  uk: {
    label: 'UK / AU (letters)', toCirc: (s) => 37.5 + 1.25 * s, fromCirc: (c) => (c - 37.5) / 1.25, min: 0, max: 33, step: 0.5,
    fmt: (s) => { const i = Math.floor(s), half = s - i >= 0.5 ? '½' : ''; return (i < 26 ? UK[i] : `Z+${i - 25}`) + half; },
  },
  eu: { label: 'EU / ISO / FR (circ. mm)', toCirc: (s) => s, fromCirc: (c) => c, min: 38, max: 80, step: 0.5 },
  de: { label: 'Germany (Ø mm)', toCirc: (s) => Math.PI * s, fromCirc: (c) => c / Math.PI, min: 12, max: 25.5, step: 0.25 },
  ch: { label: 'Swiss / Italy / Spain', toCirc: (s) => s + 40, fromCirc: (c) => c - 40, min: 0, max: 40, step: 0.5 },
  in: { label: 'India', toCirc: (s) => s + 40, fromCirc: (c) => c - 40, min: 1, max: 36, step: 0.5 },
  jp: { label: 'Japan', toCirc: (s) => Math.PI * (12.67 + 0.333 * s), fromCirc: (c) => (c / Math.PI - 12.67) / 0.333, min: 1, max: 36, step: 0.5 },
  cn: { label: 'China / Hong Kong', toCirc: (s) => Math.PI * (12.67 + 0.333 * s), fromCirc: (c) => (c / Math.PI - 12.67) / 0.333, min: 1, max: 36, step: 0.5 },
  dmm: { label: 'Diameter (mm)', toCirc: (s) => Math.PI * s, fromCirc: (c) => c / Math.PI, min: 10, max: 30, step: 0.05 },
  cmm: { label: 'Circumference (mm)', toCirc: (s) => s, fromCirc: (c) => c, min: 32, max: 95, step: 0.1 },
  din: { label: 'Diameter (inch)', toCirc: (s) => Math.PI * s * 25.4, fromCirc: (c) => c / Math.PI / 25.4, min: 0.4, max: 1.2, step: 0.005 },
  cin: { label: 'Circumference (inch)', toCirc: (s) => s * 25.4, fromCirc: (c) => c / 25.4, min: 1.3, max: 3.7, step: 0.01 },
};
/** Convert a size between systems keeping the same circumference, snapped to the target step. */
export function convertSize(s: number, from: string, to: string) {
  const t = SIZES[to], v = t.fromCirc(SIZES[from].toCirc(s));
  return Math.min(t.max, Math.max(t.min, Math.round(v / t.step) * t.step));
}

// ---------- metals (g/cm³, common trade alloys) ----------
export const METALS: Record<string, { label: string; density: number; color: number }> = {
  au24: { label: '24K Gold', density: 19.32, color: 0xf2c14e },
  au22: { label: '22K Gold', density: 17.8, color: 0xf0bf55 },
  au18y: { label: '18K Yellow', density: 15.5, color: 0xe8c068 },
  au18w: { label: '18K White', density: 15.9, color: 0xdcdcd8 },
  au18r: { label: '18K Rose', density: 15.1, color: 0xe7a98b },
  au14y: { label: '14K Yellow', density: 13.1, color: 0xe5c177 },
  au14w: { label: '14K White', density: 12.6, color: 0xd9d9d4 },
  au14r: { label: '14K Rose', density: 13.0, color: 0xe6ad90 },
  au10y: { label: '10K Yellow', density: 11.6, color: 0xdfc07f },
  au9y: { label: '9K Yellow', density: 11.2, color: 0xdcc085 },
  pt950: { label: 'Platinum 950', density: 20.1, color: 0xd5d7da },
  pd950: { label: 'Palladium 950', density: 11.0, color: 0xcfd0d0 },
  ag925: { label: 'Silver 925', density: 10.36, color: 0xe4e6e8 },
  wax: { label: 'Casting wax', density: 1.0, color: 0x3d8b5a },
};
export const DWT = 1.55517384; // grams per pennyweight

// ---------- stones: density g/cm³, refractive index, dispersion ----------
export const STONES: Record<string, { label: string; density: number; ior: number; disp: number; color: number }> = {
  diamond: { label: 'Diamond', density: 3.52, ior: 2.417, disp: 0.044, color: 0xffffff },
  labdiamond: { label: 'Lab diamond', density: 3.52, ior: 2.417, disp: 0.044, color: 0xffffff },
  moissanite: { label: 'Moissanite', density: 3.21, ior: 2.65, disp: 0.104, color: 0xffffff },
  cz: { label: 'Cubic Zirconia', density: 5.7, ior: 2.15, disp: 0.06, color: 0xffffff },
  ruby: { label: 'Ruby', density: 4.0, ior: 1.77, disp: 0.018, color: 0xd0103a },
  sapphire: { label: 'Blue Sapphire', density: 4.0, ior: 1.77, disp: 0.018, color: 0x1f4fbf },
  emerald: { label: 'Emerald', density: 2.72, ior: 1.58, disp: 0.014, color: 0x1f9e5a },
  amethyst: { label: 'Amethyst', density: 2.65, ior: 1.55, disp: 0.013, color: 0x8a4fc4 },
  topaz: { label: 'Blue Topaz', density: 3.53, ior: 1.62, disp: 0.014, color: 0x5fb6e0 },
  pearl: { label: 'Pearl', density: 2.71, ior: 1.53, disp: 0, color: 0xf3ece2 },
};

// ---------- profiles (cross-sections) ----------
// Normalised: x across width (−0.5…0.5), y = height outward from the rail (0…1). CCW, starting bottom-centre.
const arc = (cx: number, cy: number, rx: number, ry: number, a0: number, a1: number, n = 12): V2[] =>
  Array.from({ length: n + 1 }, (_, i) => { const a = a0 + ((a1 - a0) * i) / n; return [cx + rx * Math.cos(a), cy + ry * Math.sin(a)] as V2; });
const P = Math.PI;
// bottom edge from (0,0) to (0.5,y0) following f, then top arc back to (-0.5,y0), then mirrored bottom edge
function profile(bottom: (x: number) => number, top: V2[]): V2[] {
  const n = 8, pts: V2[] = [];
  for (let i = 0; i <= n; i++) { const x = (0.5 * i) / n; pts.push([x, bottom(x)]); }
  pts.push(...top);
  for (let i = n; i > 0; i--) { const x = (-0.5 * i) / n; pts.push([x, bottom(-x)]); }
  return pts;
}
const flatB = () => 0;
export const PROFILES: Record<string, { label: string; pts: V2[] }> = {
  comfort: { label: 'Comfort fit', pts: profile((x) => 0.6 * x * x, arc(0, 0.15, 0.5, 0.85, 0, P, 20).slice(1, 20)) },
  dshape: { label: 'D shape', pts: profile(flatB, arc(0, 0, 0.5, 1, 0, P, 20).slice(1, 20)) },
  flat: { label: 'Flat', pts: profile(flatB, [[0.5, 0.94], [0.47, 1], [-0.47, 1], [-0.5, 0.94]]) },
  square: { label: 'Square', pts: profile(flatB, [[0.5, 1], [-0.5, 1]]) },
  euro: { label: 'Euro (flat sides, domed top)', pts: profile(flatB, [[0.5, 0.6], ...arc(0, 0.6, 0.5, 0.4, 0, P, 16).slice(1, 16), [-0.5, 0.6]]) },
  knife: { label: 'Knife edge', pts: profile(flatB, [[0.5, 0.3], [0.03, 1], [-0.03, 1], [-0.5, 0.3]]) },
  bevel: { label: 'Bevelled', pts: profile(flatB, [[0.5, 0.6], [0.3, 1], [-0.3, 1], [-0.5, 0.6]]) },
  concave: { label: 'Concave top', pts: profile(flatB, [[0.5, 1], ...arc(0, 1.3, 0.5, 0.45, -0.2 * P, -0.8 * P, 12).slice(1, 12), [-0.5, 1]]) },
  round: { label: 'Round wire', pts: profile((x) => 0.5 - Math.sqrt(Math.max(0, 0.25 - x * x)), arc(0, 0.5, 0.5, 0.5, 0, P, 20).slice(1, 20)) },
};

// ---------- gem shapes ----------
export type GemShape = { label: string; family: 'brilliant' | 'step'; depth: number; ratio: number; presets: number[][] };
const sq = (s: number[]) => s.map((d) => [d, d]);
export const GEM_SHAPES: Record<string, GemShape> = {
  round: { label: 'Round', family: 'brilliant', depth: 61.5, ratio: 1, presets: sq([0.8, 1, 1.1, 1.2, 1.3, 1.5, 1.7, 2, 2.5, 3, 3.5, 4, 4.5, 5, 5.5, 6, 6.5, 7, 7.5, 8, 8.5, 9, 10, 11, 12]) },
  oval: { label: 'Oval', family: 'brilliant', depth: 60, ratio: 1.4, presets: [[5, 3], [6, 4], [7, 5], [8, 6], [8.5, 6.5], [9, 7], [10, 8], [12, 10], [14, 10]] },
  cushion: { label: 'Cushion', family: 'brilliant', depth: 64, ratio: 1, presets: sq([3, 4, 5, 5.5, 6, 6.5, 7, 7.5, 8, 9, 10]) },
  princess: { label: 'Princess', family: 'brilliant', depth: 70, ratio: 1, presets: sq([1.5, 2, 2.5, 3, 3.5, 4, 4.5, 5, 5.5, 6, 6.5, 7]) },
  radiant: { label: 'Radiant', family: 'brilliant', depth: 66, ratio: 1.3, presets: [[5, 4], [6, 4.5], [7, 5], [8, 6], [9, 7], [10, 8]] },
  pear: { label: 'Pear', family: 'brilliant', depth: 60, ratio: 1.5, presets: [[5, 3], [6, 4], [7, 5], [8, 5], [9, 6], [10, 7], [12, 8]] },
  marquise: { label: 'Marquise', family: 'brilliant', depth: 59, ratio: 2, presets: [[4, 2], [5, 2.5], [6, 3], [8, 4], [10, 5], [12, 6]] },
  heart: { label: 'Heart', family: 'brilliant', depth: 60, ratio: 1, presets: sq([4, 5, 6, 7, 8, 9, 10]) },
  trillion: { label: 'Trillion', family: 'brilliant', depth: 45, ratio: 1, presets: sq([4, 5, 6, 7, 8, 9, 10]) },
  emerald: { label: 'Emerald', family: 'step', depth: 64, ratio: 1.4, presets: [[5, 3], [6, 4], [7, 5], [8, 6], [9, 7], [10, 8], [12, 10]] },
  asscher: { label: 'Asscher', family: 'step', depth: 66, ratio: 1, presets: sq([4, 5, 5.5, 6, 6.5, 7, 8]) },
  baguette: { label: 'Baguette', family: 'step', depth: 60, ratio: 2, presets: [[2, 1], [3, 1.5], [4, 2], [5, 2.5], [6, 3]] },
  octagon: { label: 'Octagon', family: 'step', depth: 64, ratio: 1, presets: sq([4, 5, 6, 7, 8, 10]) },
  hexagon: { label: 'Hexagon', family: 'step', depth: 62, ratio: 1.15, presets: [[4.6, 4], [5.75, 5], [6.9, 6], [8, 7]] },
  halfmoon: { label: 'Half moon', family: 'step', depth: 55, ratio: 0.5, presets: [[3, 6], [4, 8], [5, 10]] },
};
export const CUTS = { diamond: 'Faceted', cabochon: 'Cabochon', pearl: 'Pearl' };
