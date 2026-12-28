import type { BridgethingClient } from '@bridgething/client';
import { Saves } from './saves';

export type TankModule = {
  FS: {
    mkdir: (path: string) => void;
    mount: (fs: unknown, opts: object, path: string) => void;
    syncfs: (populate: boolean, cb: (err: unknown) => void) => void;
    writeFile: (path: string, data: Uint8Array) => void;
    readFile: (path: string) => Uint8Array;
    readdir: (path: string) => string[];
    stat: (path: string) => { mode: number; size: number; mtime: Date };
    isDir: (mode: number) => boolean;
    unlink: (path: string) => void;
  };
  IDBFS: unknown;
  HEAPU8: Uint8Array;
  _pt_init: () => number;
  _pt_tick: (dt: number) => void;
  _pt_touch: (down: number, x: number, y: number) => void;
  _pt_key: (key: number, down: number) => void;
  _pt_dial: (dir: number) => void;
  _pt_page_open: () => number;
  _pt_take_brightness: () => number;
  _pt_set_brightness: (pct: number, auto: number) => void;
  _pt_sleep: (on: number) => void;
  _pt_save: () => number;
  _pt_set_unix: (t: number) => void;
  _pt_rgba: () => number;
  _pt_width: () => number;
  _pt_height: () => number;
  _pt_llm_ok: () => number;
  _pt_advisor_ready: (ok: number, schema: number) => void;
  _pt_advisor_done: (
    fish: number,
    gen: number,
    id: number,
    urgency: number,
    confidence: number,
    runner_up: number,
    damaged: number,
  ) => void;
};

declare global {
  interface Window {
    createTank?: (opts?: object) => Promise<TankModule>;
    __ptAdvisorRequest?: (fish: number, gen: number, state: string) => void;
  }
}

function loadScript(src: string): Promise<void> {
  return new Promise((resolve, reject) => {
    const done = () => {
      if (window.createTank) resolve();
      else reject(new Error('tank.js did not export createTank'));
    };
    const existing = document.querySelector(`script[data-tank]`) as HTMLScriptElement | null;
    if (existing) {
      if (window.createTank) {
        resolve();
        return;
      }
      existing.addEventListener('load', done, { once: true });
      existing.addEventListener('error', () => reject(new Error(`failed to load ${src}`)), { once: true });
      return;
    }
    const el = document.createElement('script');
    el.src = src;
    el.async = true;
    el.dataset.tank = '1';
    el.onload = done;
    el.onerror = () => reject(new Error(`failed to load ${src}`));
    document.head.appendChild(el);
  });
}

let syncChain: Promise<void> = Promise.resolve();

function syncfs(mod: TankModule, populate: boolean): Promise<void> {
  const run = syncChain.then(
    () =>
      new Promise<void>((resolve, reject) => {
        mod.FS.syncfs(populate, err => (err ? reject(err) : resolve()));
      }),
  );
  syncChain = run.catch(() => undefined);
  return run;
}

let advisorBoot: Promise<boolean> | null = null;

function startAdvisor(mod: TankModule): Promise<boolean> {
  if (advisorBoot) return advisorBoot;
  advisorBoot = new Promise(resolve => {
    const worker = new Worker('./advisor_worker.js');
    window.__ptAdvisorRequest = (fish, gen, state) => {
      worker.postMessage({ type: 'infer', fish, gen, state });
    };
    worker.onmessage = ev => {
      const d = ev.data;
      if (d.type === 'ready') {
        mod._pt_advisor_ready(d.ok ? 1 : 0, d.schema | 0);
        resolve(!!d.ok);
        return;
      }
      if (d.type === 'goal') {
        mod._pt_advisor_done(d.fish, d.gen, d.id, d.urgency, d.confidence, d.runner_up, d.damaged ? 1 : 0);
        return;
      }
      if (d.type === 'fail') {
        mod._pt_advisor_done(d.fish, d.gen, 8, 5, 1, 8, 0);
      }
    };
    worker.onerror = () => {
      mod._pt_advisor_ready(0, 0);
      resolve(false);
    };
    worker.postMessage({ type: 'load', model: './model_q4.bin', tok: './tokenizer.bin' });
  });
  return advisorBoot;
}

let saves: Saves | null = null;
let bootPromise: Promise<TankModule> | null = null;

export function bootTank(client: BridgethingClient, wallClock: Promise<number | null>): Promise<TankModule> {
  if (!bootPromise) bootPromise = bootTankOnce(client, wallClock);
  return bootPromise;
}

async function bootTankOnce(client: BridgethingClient, wallClock: Promise<number | null>): Promise<TankModule> {
  await loadScript('./tank.js');
  if (!window.createTank) throw new Error('tank.js did not export createTank');
  const mod = await window.createTank();
  try {
    mod.FS.mkdir('/save');
  } catch {
    /* already there */
  }
  try {
    mod.FS.mkdir('/save/frame');
  } catch {
    /* already there */
  }
  mod.FS.mount(mod.IDBFS, {}, '/save');
  const advisor = startAdvisor(mod);
  // a browser copy that cannot be read is no reason to stop: the stored one is the one that counts
  await syncfs(mod, true).catch(() => undefined);
  saves = new Saves(client, mod);
  await saves.restore();
  await advisor;
  // init lives the time since the last save, so the clock has to be right before it
  const unix = await wallClock;
  if (unix) mod._pt_set_unix(unix);
  mod._pt_init();
  persistTank(mod).catch(() => undefined);
  return mod;
}

/** The daemon files writes under the app on screen, so a page on its way out keeps to the browser's copy. */
export async function persistTank(mod: TankModule, leaving = false): Promise<void> {
  mod._pt_save();
  saves?.mark();
  const local = syncfs(mod, false);
  if (!leaving) await saves?.store();
  await local;
}

let blitBuf: Uint8ClampedArray<ArrayBuffer> | null = null;
let blitImage: ImageData | null = null;

export function blitTank(mod: TankModule, ctx: CanvasRenderingContext2D): void {
  const w = mod._pt_width();
  const h = mod._pt_height();
  const ptr = mod._pt_rgba();
  const n = w * h * 4;
  if (!blitBuf || blitBuf.length !== n) {
    blitBuf = new Uint8ClampedArray(new ArrayBuffer(n));
    blitImage = new ImageData(blitBuf, w, h);
  }
  blitBuf.set(mod.HEAPU8.subarray(ptr, ptr + n));
  ctx.putImageData(blitImage!, 0, 0);
}
