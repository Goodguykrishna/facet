// Geometry runs here so the UI never blocks while builders rebuild.
import Module from 'manifold-3d';
import wasmUrl from 'manifold-3d/manifold.wasm?url';
import { initKernel, evaluate, type Node } from './kernel.ts';

const ready = Module({ locateFile: () => wasmUrl }).then(initKernel);
let pending: { seq: number; nodes: Node[] } | null = null;
let busy = false;

async function pump() {
  if (busy || !pending) return;
  busy = true;
  const job = pending; pending = null;
  await ready;
  const { parts, stats } = evaluate(job.nodes);
  const transfer = parts.flatMap((p) => [p.positions.buffer, p.indices.buffer]);
  (self as any).postMessage({ seq: job.seq, parts, stats }, transfer);
  busy = false;
  pump();
}

self.onmessage = (e: MessageEvent) => { pending = e.data; pump(); }; // latest request wins
