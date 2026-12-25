import type { BridgethingClient } from '@bridgething/client';
import type { TankModule } from './tank';

const ROOT = '/save';
const STAMP = `${ROOT}/stamp`;
const REGION = 64 * 1024;
const SLOTS = ['tank_a', 'tank_b'] as const;

// parts holds one hash per region of a big file, '' for a region that is all 0xff
type Big = { size: number; parts: string[] };
type Header = { v: 1; stamp: number; files: Record<string, string>; big: Record<string, Big> };
type Encoded = Big & { mtime: number; regions: string[] };

const pause = (ms: number) => new Promise<void>(r => setTimeout(r, ms));

function toBase64(bytes: Uint8Array): string {
  let s = '';
  for (let i = 0; i < bytes.length; i += 8192) s += String.fromCharCode(...bytes.subarray(i, i + 8192));
  return btoa(s);
}

const fromBase64 = (s: string) => Uint8Array.from(atob(s), c => c.charCodeAt(0));

function hash(s: string): string {
  let a = 0xdeadbeef;
  let b = 0x41c6ce57;
  for (let i = 0; i < s.length; i++) {
    const c = s.charCodeAt(i);
    a = Math.imul(a ^ c, 2654435761);
    b = Math.imul(b ^ c, 1597334677);
  }
  return `${(a >>> 0).toString(36)}.${(b >>> 0).toString(36)}`;
}

/**
 * The browser's own storage can be lost whole when the power is pulled. The daemon's store is on disk before it answers,
 * so it holds the save that counts: two slots written in turn, header last, so one is always complete.
 */
export class Saves {
  private slots: (Header | null)[] = [null, null];
  private next = 0;
  private stamp = 0;
  private encoded = new Map<string, Encoded>();
  private chain: Promise<void> = Promise.resolve();

  constructor(
    private client: BridgethingClient,
    private mod: TankModule,
  ) {}

  /** Puts the stored save in place of the browser's copy when it is newer. Waits for the daemon: a guess loses a tank. */
  async restore(): Promise<void> {
    const local = this.localStamp();
    const found: { header: Header; files: Map<string, Uint8Array>; slot: number }[] = [];
    for (let i = 0; i < SLOTS.length; i++) {
      const got = await this.readSlot(SLOTS[i]);
      if (!got) continue;
      this.slots[i] = got.header;
      found.push({ ...got, slot: i });
    }
    found.sort((a, b) => b.header.stamp - a.header.stamp);
    const best = found[0];
    this.stamp = Math.max(local, best?.header.stamp ?? 0);
    if (!best) return;
    this.next = 1 - best.slot;
    if (best.header.stamp <= local) return;
    for (const path of this.walk(ROOT)) if (!best.files.has(path)) this.mod.FS.unlink(path);
    for (const [path, data] of best.files) {
      this.makeParents(path);
      this.mod.FS.writeFile(path, data);
    }
  }

  /** Call before the browser's copy is synced, so both copies carry the same stamp. */
  mark(): void {
    this.mod.FS.writeFile(STAMP, new TextEncoder().encode(String(++this.stamp)));
  }

  store(): Promise<void> {
    const run = this.chain.then(() => this.write());
    this.chain = run.catch(() => undefined);
    return run;
  }

  private async write(): Promise<void> {
    const slot = this.next;
    const name = SLOTS[slot];
    const had = this.slots[slot];
    const header: Header = { v: 1, stamp: this.localStamp(), files: {}, big: {} };
    const puts: [string, string][] = [];
    for (const path of this.walk(ROOT)) {
      if (this.mod.FS.stat(path).size <= REGION) {
        header.files[path] = toBase64(this.mod.FS.readFile(path));
        continue;
      }
      const e = this.encode(path);
      header.big[path] = { size: e.size, parts: e.parts };
      e.parts.forEach((h, i) => {
        if (h && had?.big[path]?.parts[i] !== h) puts.push([`${name}:${path}:${i}`, e.regions[i]]);
      });
    }
    // unknown until every part and the header are in
    this.slots[slot] = null;
    for (const [key, value] of puts) await this.put(key, value);
    await this.put(name, JSON.stringify(header));
    this.slots[slot] = header;
    this.next = 1 - slot;
  }

  private encode(path: string): Encoded {
    const mtime = Number(this.mod.FS.stat(path).mtime);
    const old = this.encoded.get(path);
    if (old && old.mtime === mtime) return old;
    const data = this.mod.FS.readFile(path);
    const regions: string[] = [];
    for (let i = 0; i < data.length; i += REGION) {
      const part = data.subarray(i, i + REGION);
      regions.push(part.every(v => v === 0xff) ? '' : toBase64(part));
    }
    const e = { mtime, size: data.length, regions, parts: regions.map(r => r && hash(r)) };
    this.encoded.set(path, e);
    return e;
  }

  private async readSlot(name: string): Promise<{ header: Header; files: Map<string, Uint8Array> } | null> {
    const raw = await this.get(name);
    if (!raw) return null;
    try {
      const header = JSON.parse(raw) as Header;
      if (header.v !== 1) return null;
      const files = new Map<string, Uint8Array>();
      for (const [path, data] of Object.entries(header.files)) files.set(path, fromBase64(data));
      for (const [path, { size, parts }] of Object.entries(header.big)) {
        const data = new Uint8Array(size).fill(0xff);
        for (let i = 0; i < parts.length; i++) {
          if (!parts[i]) continue;
          const part = await this.get(`${name}:${path}:${i}`);
          if (!part || hash(part) !== parts[i]) throw new Error(`part ${i} of ${path}`);
          data.set(fromBase64(part), i * REGION);
        }
        files.set(path, data);
      }
      return { header, files };
    } catch (err) {
      console.warn('damaged save', name, err);
      return null;
    }
  }

  private async get(key: string): Promise<string | null> {
    for (;;) {
      const res = await this.client.store.get({ key }, { timeoutMs: 5000 }).catch(() => null);
      if (res?.ok) return res.response.value;
      await pause(500);
    }
  }

  private async put(key: string, value: string): Promise<void> {
    const res = await this.client.store.put({ key, value }, { timeoutMs: 10_000 });
    if (!res.ok) throw new Error(`store refused ${key}`);
  }

  private makeParents(path: string): void {
    for (let i = path.indexOf('/', 1); i > 0; i = path.indexOf('/', i + 1)) {
      try {
        this.mod.FS.mkdir(path.slice(0, i));
      } catch {
        /* already there */
      }
    }
  }

  private localStamp(): number {
    try {
      return Number(new TextDecoder().decode(this.mod.FS.readFile(STAMP))) || 0;
    } catch {
      return 0;
    }
  }

  private walk(dir: string): string[] {
    const { FS } = this.mod;
    return FS.readdir(dir)
      .filter(n => n !== '.' && n !== '..')
      .flatMap(n => {
        const path = `${dir}/${n}`;
        return FS.isDir(FS.stat(path).mode) ? this.walk(path) : [path];
      });
  }
}
