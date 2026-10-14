// Facet UI: Blender-style shell around the parametric jewellery kernel (which runs in a worker).
import * as THREE from 'three';
import { OrbitControls } from 'three/addons/controls/OrbitControls.js';
import { RoomEnvironment } from 'three/addons/environments/RoomEnvironment.js';
import { ViewHelper } from 'three/addons/helpers/ViewHelper.js';
import { toCreasedNormals } from 'three/addons/utils/BufferGeometryUtils.js';
import { BUILDERS, METALS, STONES, defaultScene, toSTL, type Node, type Part, type Stats, type ParamDef } from './kernel.ts';

declare global {
  interface Window {
    facet?: { saveFile(name: string, data: ArrayBuffer | Uint8Array, filters: any[]): Promise<string | null>; openFile(filters: any[]): Promise<{ path: string; text: string } | null>; platform: string };
    __facetReady?: boolean;
    __facetStats?: Stats;
  }
}

const $ = <T extends HTMLElement = HTMLElement>(s: string) => document.querySelector(s) as T;
const h = (tag: string, attrs: Record<string, any> = {}, ...kids: (Node_ | string | null | false)[]) => {
  const el = document.createElement(tag);
  for (const [k, v] of Object.entries(attrs)) {
    if (k.startsWith('on')) el.addEventListener(k.slice(2), v);
    else if (k === 'class') el.className = v;
    else if (v !== undefined && v !== false) el.setAttribute(k, v === true ? '' : v);
  }
  for (const c of kids) if (c) el.append(c);
  return el;
};
type Node_ = globalThis.Node;
if (window.facet?.platform === 'darwin') document.body.classList.add('mac');

// ---------------- document state + undo ----------------

let nodes: Node[] = defaultScene();
let selected: string | null = 'n1';
let docPath: string | null = null;
let lastParts: Part[] = [];
let lastStats: Stats | null = null;
const history: string[] = [JSON.stringify(nodes)];
let hIdx = 0;

const clone = (v: Node[]) => JSON.parse(JSON.stringify(v)) as Node[];
function commit() {
  const snap = JSON.stringify(nodes);
  if (snap === history[hIdx]) return;
  history.splice(hIdx + 1);
  history.push(snap);
  hIdx = history.length - 1;
}
function undo() { if (hIdx > 0) { nodes = JSON.parse(history[--hIdx]); changed(true); } }
function redo() { if (hIdx < history.length - 1) { nodes = JSON.parse(history[++hIdx]); changed(true); } }

let nextId = 1 + Math.max(0, ...nodes.map((n) => +n.id.slice(1)));
function addNode(type: string) {
  const def = BUILDERS[type];
  const params = { ...def.defaults };
  for (const p of def.params) {
    if (p.kind !== 'ref') continue;
    const sel = nodes.find((n) => n.id === selected && n.type === p.refType);
    params[p.key] = (sel ?? [...nodes].reverse().find((n) => n.type === p.refType))?.id ?? '';
  }
  const count = nodes.filter((n) => n.type === type).length;
  const node: Node = { id: 'n' + nextId++, type, name: def.label + (count ? ` ${count + 1}` : ''), visible: true, params };
  nodes.push(node);
  selected = node.id;
  commit(); changed(true);
}
function deleteSelected() {
  if (!selected) return;
  nodes = nodes.filter((n) => n.id !== selected);
  selected = nodes.at(-1)?.id ?? null;
  commit(); changed(true);
}

// ---------------- geometry worker ----------------

const worker = new Worker(new URL('./worker.ts', import.meta.url), { type: 'module' });
let seq = 0, shownSeq = 0;
function build() {
  $('#vp-busy').classList.add('on');
  worker.postMessage({ seq: ++seq, nodes: clone(nodes) });
}
worker.onmessage = (e: MessageEvent<{ seq: number; parts: Part[]; stats: Stats }>) => {
  if (e.data.seq < shownSeq) return;
  shownSeq = e.data.seq;
  lastParts = e.data.parts;
  lastStats = e.data.stats;
  if (shownSeq === seq) $('#vp-busy').classList.remove('on');
  applyParts(lastParts);
  renderStatus();
  renderErrors();
  if (!window.__facetReady) { frame(); requestAnimationFrame(() => { window.__facetReady = true; }); }
  window.__facetStats = lastStats;
  if (!selected || selected === '__scene') renderProps(); // live report
};

function changed(rebuild: boolean) {
  renderOutliner();
  renderProps();
  if (rebuild) build();
}

// ---------------- viewport ----------------

const vp = $('#viewport');
const renderer = new THREE.WebGLRenderer({ antialias: true, preserveDrawingBuffer: true });
renderer.setPixelRatio(Math.min(devicePixelRatio, 2));
renderer.toneMapping = THREE.ACESFilmicToneMapping;
renderer.toneMappingExposure = 1.05;
renderer.autoClear = false;
vp.prepend(renderer.domElement);

const scene = new THREE.Scene();
const pmrem = new THREE.PMREMGenerator(renderer);
const envMap = pmrem.fromScene(new RoomEnvironment(), 0.03).texture;
scene.environment = envMap;

const camera = new THREE.PerspectiveCamera(28, 1, 0.1, 2000);
camera.position.set(28, 22, 52);
const controls = new OrbitControls(camera, renderer.domElement);
controls.enableDamping = true;
controls.dampingFactor = 0.12;
controls.zoomToCursor = true;
controls.target.set(0, 4, 0);

const grid = new THREE.GridHelper(80, 80, 0x5a5a5a, 0x474747);
(grid.material as THREE.Material).transparent = true;
(grid.material as THREE.Material).opacity = 0.6;
scene.add(grid);
const axes = new THREE.Group();
const axisLine = (to: THREE.Vector3, color: number) =>
  new THREE.Line(new THREE.BufferGeometry().setFromPoints([to.clone().multiplyScalar(-40), to.clone().multiplyScalar(40)]), new THREE.LineBasicMaterial({ color, transparent: true, opacity: 0.55 }));
axes.add(axisLine(new THREE.Vector3(1, 0, 0), 0xb54a4a), axisLine(new THREE.Vector3(0, 0, 1), 0x6f9a3a));
scene.add(axes);

const viewHelper = new ViewHelper(camera, renderer.domElement);
viewHelper.center = controls.target;
renderer.domElement.addEventListener('pointerup', (e) => { if (viewHelper.handleClick(e)) e.stopImmediatePropagation(); });

const partGroup = new THREE.Group();
scene.add(partGroup);

type Shading = 'material' | 'studio' | 'clay';
let shading: Shading = 'material';
const bgColor: Record<Shading, number> = { material: 0x3c3c3c, studio: 0xf4f4f2, clay: 0x3c3c3c };

function metalMaterial(key: string) {
  if (shading === 'clay') return new THREE.MeshStandardMaterial({ color: 0xb9b4ad, roughness: 0.55, metalness: 0 });
  return new THREE.MeshPhysicalMaterial({ color: METALS[key]?.color ?? 0xdddddd, metalness: 1, roughness: 0.14, envMapIntensity: 1.25, clearcoat: 0.2 });
}
function gemMaterial(key: string) {
  const s = STONES[key] ?? STONES.diamond;
  if (shading === 'clay') return new THREE.MeshStandardMaterial({ color: 0x8fa6c4, roughness: 0.3, flatShading: true });
  const colored = s.color !== 0xffffff;
  return new THREE.MeshPhysicalMaterial({
    color: 0xffffff, metalness: 0, roughness: 0, transmission: 1, thickness: 1.6, ior: s.ior,
    dispersion: (s.disp / 0.044) * 2.5, flatShading: true, specularIntensity: 1, envMapIntensity: 1.6,
    attenuationColor: new THREE.Color(s.color), attenuationDistance: colored ? 0.9 : Infinity,
  });
}

function applyParts(parts: Part[]) {
  for (const m of [...partGroup.children] as THREE.Mesh[]) {
    m.geometry.dispose(); (m.material as THREE.Material).dispose(); partGroup.remove(m);
  }
  const box = new THREE.Box3();
  for (const p of parts) {
    let geo = new THREE.BufferGeometry();
    geo.setAttribute('position', new THREE.BufferAttribute(p.positions, 3));
    geo.setIndex(new THREE.BufferAttribute(p.indices, 1));
    if (p.role === 'metal') geo = toCreasedNormals(geo, (34 * Math.PI) / 180);
    else geo.computeVertexNormals();
    const mesh = new THREE.Mesh(geo, p.role === 'metal' ? metalMaterial(p.material) : gemMaterial(p.material));
    mesh.userData = { nodeId: p.nodeId, role: p.role };
    partGroup.add(mesh);
    geo.computeBoundingBox();
    box.union(geo.boundingBox!);
  }
  if (!box.isEmpty()) { grid.position.y = box.min.y - 0.02; axes.position.y = grid.position.y; }
  highlight();
}

function highlight() {
  for (const m of partGroup.children as THREE.Mesh[]) {
    const mat = m.material as THREE.MeshPhysicalMaterial;
    if (!mat.emissive) continue;
    mat.emissive.setHex(m.userData.nodeId === selected ? (m.userData.role === 'gem' ? 0x0e2240 : 0x1b2c4a) : 0x000000);
  }
}

function setShading(mode: Shading) {
  shading = mode;
  document.querySelectorAll('#shading button').forEach((b) => b.classList.toggle('on', (b as HTMLElement).dataset.mode === mode));
  grid.visible = axes.visible = mode !== 'studio';
  applyParts(lastParts);
}

function partsBox() {
  const box = new THREE.Box3();
  partGroup.children.forEach((m) => box.expandByObject(m));
  return box.isEmpty() ? new THREE.Box3(new THREE.Vector3(-12, -12, -4), new THREE.Vector3(12, 18, 4)) : box;
}
function frame(dir?: THREE.Vector3) {
  const box = partsBox();
  const c = box.getCenter(new THREE.Vector3());
  const r = box.getBoundingSphere(new THREE.Sphere()).radius;
  const d = (r / Math.sin(THREE.MathUtils.degToRad(camera.fov / 2))) * 1.08;
  const v = dir ?? camera.position.clone().sub(controls.target).normalize();
  controls.target.copy(c);
  camera.position.copy(c).addScaledVector(v.normalize(), d);
  camera.up.set(0, 1, 0);
  controls.update();
}
const views: Record<string, THREE.Vector3> = {
  front: new THREE.Vector3(0, 0, 1), side: new THREE.Vector3(1, 0, 0), top: new THREE.Vector3(0, 1, 0.0001),
};

// click-select in viewport (ignore drags)
const ray = new THREE.Raycaster();
let downAt: [number, number] | null = null;
renderer.domElement.addEventListener('pointerdown', (e) => { downAt = [e.clientX, e.clientY]; });
renderer.domElement.addEventListener('pointerup', (e) => {
  if (!downAt || Math.hypot(e.clientX - downAt[0], e.clientY - downAt[1]) > 4) return;
  const r = renderer.domElement.getBoundingClientRect();
  ray.setFromCamera(new THREE.Vector2(((e.clientX - r.left) / r.width) * 2 - 1, -((e.clientY - r.top) / r.height) * 2 + 1), camera);
  const hit = ray.intersectObjects(partGroup.children, false)[0];
  selected = hit ? hit.object.userData.nodeId : '__scene';
  highlight(); renderOutliner(); renderProps();
});

function resize() {
  const { clientWidth: w, clientHeight: hgt } = vp;
  renderer.setSize(w, hgt, false);
  camera.aspect = w / hgt;
  camera.updateProjectionMatrix();
}
new ResizeObserver(resize).observe(vp);
resize();

const clock = new THREE.Clock();
renderer.setAnimationLoop(() => {
  const dt = clock.getDelta();
  if (viewHelper.animating) viewHelper.update(dt);
  controls.update();
  renderer.setClearColor(bgColor[shading]);
  renderer.clear();
  renderer.render(scene, camera);
  viewHelper.render(renderer);
});

// ---------------- outliner ----------------

const typeIcon: Record<string, string> = { shank: '◯', gem: '◆', head: '♆', pave: '⁘' };
function renderOutliner() {
  const list = $('#outliner-list');
  list.replaceChildren(
    h('div', { class: 'ol-row' + (selected === '__scene' ? ' sel' : ''), onclick: () => select('__scene') },
      h('span', { class: 'ico' }, '▤'), h('span', { class: 'name' }, 'Scene'), h('span', { class: 'sub' }, `${nodes.length} items`)),
    ...nodes.map((n) => {
      const nameEl = h('span', { class: 'name' }, n.name);
      nameEl.addEventListener('dblclick', () => {
        const inp = h('input', { value: n.name }) as HTMLInputElement;
        const done = () => { n.name = inp.value.trim() || n.name; commit(); changed(false); };
        inp.addEventListener('keydown', (e) => { e.stopPropagation(); if (e.key === 'Enter') done(); if (e.key === 'Escape') changed(false); });
        inp.addEventListener('blur', done);
        nameEl.replaceChildren(inp); inp.focus(); inp.select();
      });
      return h('div', { class: 'ol-row' + (n.id === selected ? ' sel' : ''), style: 'padding-left:24px', onclick: () => select(n.id) },
        h('span', { class: 'ico' }, typeIcon[n.type] ?? '•'),
        nameEl,
        h('span', { class: 'eye' + (n.visible ? '' : ' off'), title: 'Hide (H)', onclick: (e: Event) => { e.stopPropagation(); n.visible = !n.visible; commit(); changed(true); } }, '👁'),
      );
    }),
  );
}
function select(id: string) { selected = id; highlight(); renderOutliner(); renderProps(); }

// ---------------- properties ----------------

function numberField(def: Extract<ParamDef, { kind: 'number' }>, get: () => number, set: (v: number, final: boolean) => void) {
  const decimals = Math.max(0, -Math.floor(Math.log10(def.step) + 1e-9));
  const fmt = (v: number) => v.toFixed(decimals) + (def.unit ? (def.unit === '°' ? '°' : ' ' + def.unit) : '');
  const fill = h('div', { class: 'fill' });
  const label = h('span');
  const el = h('div', { class: 'num', title: 'Drag to scrub · click to type · Shift = fine' }, fill, label);
  const show = () => { const v = get(); label.textContent = fmt(v); fill.style.width = `${((v - def.min) / (def.max - def.min)) * 100}%`; };
  const clamp = (v: number) => Math.min(def.max, Math.max(def.min, Math.round(v / def.step) * def.step));
  show();
  el.addEventListener('pointerdown', (e) => {
    if ((e.target as HTMLElement).tagName === 'INPUT') return;
    const x0 = e.clientX, v0 = get();
    let dragging = false;
    el.setPointerCapture(e.pointerId);
    const move = (m: PointerEvent) => {
      const dx = m.clientX - x0;
      if (!dragging && Math.abs(dx) < 3) return;
      dragging = true;
      const range = def.max - def.min;
      const per = Math.max(def.step, range / 400) * (m.shiftKey ? 0.1 : 1);
      set(clamp(v0 + dx * per), false); show();
    };
    const up = () => {
      el.removeEventListener('pointermove', move); el.removeEventListener('pointerup', up);
      if (dragging) { set(get(), true); return; }
      const inp = h('input', { value: String(+get().toFixed(decimals)) }) as HTMLInputElement;
      el.append(inp); inp.focus(); inp.select();
      const done = (ok: boolean) => {
        if (ok) { const v = parseFloat(inp.value); if (Number.isFinite(v)) set(clamp(v), true); }
        inp.remove(); show();
      };
      inp.addEventListener('keydown', (k) => { k.stopPropagation(); if (k.key === 'Enter') done(true); if (k.key === 'Escape') done(false); });
      inp.addEventListener('blur', () => inp.isConnected && done(true));
    };
    el.addEventListener('pointermove', move); el.addEventListener('pointerup', up);
  });
  return el;
}

function renderProps() {
  const body = $('#props-body');
  const n = nodes.find((x) => x.id === selected);
  if (!n) { $('#props-title').textContent = 'Scene · Production report'; body.replaceChildren(reportPanel()); return; }
  const def = BUILDERS[n.type];
  $('#props-title').textContent = `${def.label} · ${n.name}`;
  const rows = def.params.map((p) => {
    let field: HTMLElement;
    if (p.kind === 'number') {
      field = numberField(p, () => n.params[p.key], (v, final) => { n.params[p.key] = v; build(); if (final) commit(); });
    } else {
      const options = p.kind === 'enum' ? Object.entries(p.options) : nodes.filter((x) => x.type === p.refType).map((x) => [x.id, x.name]);
      const sel = h('select', { onchange: (e: Event) => { n.params[p.key] = (e.target as HTMLSelectElement).value; commit(); build(); } },
        ...(p.kind === 'ref' && !options.length ? [h('option', { value: '' }, '— none —')] : []),
        ...options.map(([v, l]) => h('option', { value: v, selected: v === n.params[p.key] }, l)));
      field = sel;
    }
    return h('div', { class: 'prop' }, h('label', {}, p.label), field);
  });
  const part = lastParts.filter((p) => p.nodeId === n.id);
  const info = part.length ? h('div', { class: 'prop-group' }, h('h4', {}, 'Info'), h('div', { class: 'prop-rows' },
    ...part.map((p) => h('div', { class: 'prop' }, h('label', {}, p.role === 'metal' ? METALS[p.material].label : `${STONES[p.material].label}${p.count ? ' ×' + p.count : ''}`),
      h('span', {}, p.role === 'metal' ? `${p.weight.toFixed(3)} g · ${p.volume.toFixed(1)} mm³` : `${p.weight.toFixed(3)} ct`))))) : null;
  body.replaceChildren(
    h('div', { class: 'prop-group' }, h('h4', {}, def.label), h('div', { class: 'prop-rows' }, ...rows)),
    info ?? '',
    h('div', { class: 'hint' }, 'Drag a value to scrub it live. Click to type. ⌘Z undo · X delete · H hide'),
  );
}

function reportPanel() {
  const metal = lastParts.filter((p) => p.role === 'metal');
  const vol = metal.reduce((s, p) => s + p.volume, 0);
  const gems = lastParts.filter((p) => p.role === 'gem');
  return h('div', {},
    h('div', { class: 'prop-group' }, h('h4', {}, 'Metal weight — every alloy'), h('div', { class: 'prop-rows' },
      h('table', { class: 'report' }, ...Object.values(METALS).map((m) => h('tr', {}, h('td', {}, m.label), h('td', {}, `${((vol / 1000) * m.density).toFixed(3)} g`)))),
      h('div', { class: 'hint', style: 'padding:4px 2px' }, `Metal volume ${vol.toFixed(1)} mm³ (seats and pavé cut out)`))),
    h('div', { class: 'prop-group' }, h('h4', {}, 'Stones'), h('div', { class: 'prop-rows' },
      h('table', { class: 'report' }, ...gems.map((g) => {
        const n = nodes.find((x) => x.id === g.nodeId);
        return h('tr', {}, h('td', {}, `${n?.name ?? ''} — ${STONES[g.material].label} ×${g.count ?? 1}`), h('td', {}, `${g.weight.toFixed(3)} ct`));
      })))),
    h('div', { class: 'prop-group' }, h('h4', {}, 'Output'), h('div', { class: 'prop-rows' },
      h('button', { class: 'btn primary', onclick: () => exportSTL(false) }, 'Export metal STL for printing'),
      h('button', { class: 'btn', onclick: () => exportSTL(true) }, 'Export STL with stones'))),
  );
}

function renderStatus() {
  const s = lastStats;
  if (!s) return;
  const byMetal = new Map<string, number>();
  for (const p of lastParts) if (p.role === 'metal') byMetal.set(p.material, (byMetal.get(p.material) ?? 0) + p.weight);
  $('#statusbar').replaceChildren(
    ...[...byMetal].map(([k, g]) => h('span', {}, `${METALS[k].label} `, h('b', {}, `${g.toFixed(2)} g`))),
    h('span', {}, h('b', {}, String(s.stones)), ' stones · ', h('b', {}, `${s.carats.toFixed(2)} ct`)),
    h('span', { class: 'sp' }),
    h('span', {}, `${(s.tris / 1000).toFixed(1)}k tris`),
    h('span', {}, `rebuild ${s.ms.toFixed(0)} ms`),
  );
}
function renderErrors() {
  $('#vp-errors').replaceChildren(...(lastStats?.errors ?? []).map((e) => h('div', {}, '⚠ ' + e)));
}

// ---------------- files ----------------

async function saveBytes(name: string, data: Uint8Array | ArrayBuffer, ext: string, label: string) {
  if (window.facet) return window.facet.saveFile(name, data, [{ name: label, extensions: [ext] }]);
  const a = h('a', { href: URL.createObjectURL(new Blob([data])), download: name }) as HTMLAnchorElement;
  a.click(); return name;
}
const baseName = () => (docPath?.split(/[\\/]/).pop()?.replace(/\.[^.]+$/, '') ?? 'ring');
async function exportSTL(withGems: boolean) {
  const p = await saveBytes(`${baseName()}${withGems ? '-with-stones' : ''}.stl`, toSTL(lastParts, withGems), 'stl', 'STL mesh');
  if (p) toast(`Exported ${p}`);
}
async function saveProject() {
  const data = new TextEncoder().encode(JSON.stringify({ app: 'facet', version: 1, nodes }, null, 2));
  const p = await saveBytes(`${baseName()}.facet`, data, 'facet', 'Facet project');
  if (p) { docPath = p; $('#docname').textContent = baseName(); }
}
async function openProject() {
  let text: string | null = null;
  if (window.facet) { const r = await window.facet.openFile([{ name: 'Facet project', extensions: ['facet'] }]); if (r) { text = r.text; docPath = r.path; } }
  else {
    const inp = h('input', { type: 'file', accept: '.facet' }) as HTMLInputElement;
    inp.click();
    await new Promise((r) => inp.addEventListener('change', r, { once: true }));
    text = (await inp.files?.[0]?.text()) ?? null; docPath = inp.files?.[0]?.name ?? null;
  }
  if (!text) return;
  const doc = JSON.parse(text);
  if (doc.app !== 'facet' || !Array.isArray(doc.nodes)) return toast('Not a Facet project');
  nodes = doc.nodes; selected = nodes[0]?.id ?? null;
  nextId = 1 + Math.max(0, ...nodes.map((n) => +n.id.slice(1) || 0));
  history.splice(0, history.length, JSON.stringify(nodes)); hIdx = 0;
  $('#docname').textContent = baseName();
  changed(true); setTimeout(() => frame(), 300);
}
function newProject() {
  nodes = defaultScene(); selected = 'n1'; docPath = null; nextId = 5;
  history.splice(0, history.length, JSON.stringify(nodes)); hIdx = 0;
  $('#docname').textContent = 'Untitled';
  changed(true);
}
async function saveImage() {
  renderer.render(scene, camera);
  const blob = await new Promise<Blob | null>((r) => renderer.domElement.toBlob(r, 'image/png'));
  if (!blob) return;
  const p = await saveBytes(`${baseName()}.png`, new Uint8Array(await blob.arrayBuffer()), 'png', 'PNG image');
  if (p) toast(`Saved ${p}`);
}
function toast(msg: string) {
  const t = h('div', { style: 'position:fixed;bottom:34px;left:50%;transform:translateX(-50%);background:#222;border:1px solid #444;padding:6px 12px;border-radius:6px;z-index:99' }, msg);
  document.body.append(t); setTimeout(() => t.remove(), 2600);
}

// ---------------- menus + toolbar + keys ----------------

const mod = window.facet?.platform === 'darwin' || /Mac/.test(navigator.platform) ? '⌘' : 'Ctrl+';
type Item = [string, (() => void) | null, string?] | null;
const MENUS: Record<string, Item[]> = {
  File: [['New', newProject, `${mod}N`], ['Open…', openProject, `${mod}O`], ['Save…', saveProject, `${mod}S`], null,
    ['Export metal STL…', () => exportSTL(false), `${mod}E`], ['Export STL with stones…', () => exportSTL(true)], ['Save viewport image…', saveImage]],
  Edit: [['Undo', undo, `${mod}Z`], ['Redo', redo, `⇧${mod}Z`], null, ['Delete', deleteSelected, 'X']],
  Add: Object.entries(BUILDERS).map(([k, b]) => [b.label, () => addNode(k)] as Item),
  View: [['Front', () => frame(views.front.clone()), '1'], ['Side', () => frame(views.side.clone()), '3'], ['Top', () => frame(views.top.clone()), '7'], ['Frame all', () => frame(), 'F'], null,
    ['Material shading', () => setShading('material')], ['Studio (white)', () => setShading('studio')], ['Clay', () => setShading('clay')]],
  Report: [['Production report', () => select('__scene')]],
};
const menuBar = $('#menus');
for (const [name, items] of Object.entries(MENUS)) {
  const list = h('div', { class: 'menu-list' }, ...items.map((it) => it
    ? h('div', { class: 'menu-item', onclick: () => { closeMenus(); it[1]?.(); } }, h('span', {}, it[0]), h('span', { class: 'kbd' }, it[2] ?? ''))
    : h('div', { class: 'menu-sep' })));
  const menu = h('div', { class: 'menu' }, h('button', { onclick: (e: Event) => { e.stopPropagation(); const open = menu.classList.contains('open'); closeMenus(); if (!open) menu.classList.add('open'); } }, name), list);
  menu.addEventListener('mouseenter', () => { if (document.querySelector('.menu.open') && !menu.classList.contains('open')) { closeMenus(); menu.classList.add('open'); } });
  menuBar.append(menu);
}
function closeMenus() { document.querySelectorAll('.menu.open').forEach((m) => m.classList.remove('open')); }
document.addEventListener('click', closeMenus);

const ICONS: Record<string, string> = {
  shank: '<circle cx="12" cy="12" r="7"/><circle cx="12" cy="12" r="4.5"/>',
  gem: '<path d="M6 9l3-4h6l3 4-6 10z"/><path d="M6 9h12"/>',
  head: '<path d="M8 20l1-8M16 20l-1-8M7 6l2 6h6l2-6"/><circle cx="12" cy="8" r="3"/>',
  pave: '<circle cx="6" cy="12" r="2"/><circle cx="12" cy="12" r="2"/><circle cx="18" cy="12" r="2"/><circle cx="9" cy="7" r="1.5"/><circle cx="15" cy="7" r="1.5"/>',
};
const toolbar = $('#toolbar');
for (const [k, b] of Object.entries(BUILDERS)) {
  const t = h('div', { class: 'tool', title: `Add ${b.label}`, onclick: () => addNode(k) });
  t.innerHTML = `<svg viewBox="0 0 24 24">${ICONS[k] ?? ''}</svg>`;
  toolbar.append(t);
}

document.querySelectorAll('#shading button').forEach((b) => b.addEventListener('click', () => setShading((b as HTMLElement).dataset.mode as Shading)));
document.querySelectorAll('[data-view]').forEach((b) => b.addEventListener('click', () => {
  const v = (b as HTMLElement).dataset.view!;
  frame(v === 'frame' ? undefined : views[v].clone());
}));

window.addEventListener('keydown', (e) => {
  if ((e.target as HTMLElement).tagName === 'INPUT') return;
  const cmd = e.metaKey || e.ctrlKey;
  const k = e.key.toLowerCase();
  if (cmd && k === 'z') { e.preventDefault(); e.shiftKey ? redo() : undo(); }
  else if (cmd && k === 'y') { e.preventDefault(); redo(); }
  else if (cmd && k === 's') { e.preventDefault(); saveProject(); }
  else if (cmd && k === 'o') { e.preventDefault(); openProject(); }
  else if (cmd && k === 'n') { e.preventDefault(); newProject(); }
  else if (cmd && k === 'e') { e.preventDefault(); exportSTL(false); }
  else if (cmd) return;
  else if (k === 'x' || k === 'delete' || k === 'backspace') deleteSelected();
  else if (k === 'h') { const n = nodes.find((x) => x.id === selected); if (n) { n.visible = !n.visible; commit(); changed(true); } }
  else if (k === 'f' || k === 'home') frame();
  else if (k === '1') frame(views.front.clone());
  else if (k === '3') frame(views.side.clone());
  else if (k === '7') frame(views.top.clone());
});

changed(true);
