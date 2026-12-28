export type ClockFace = {
  time: string;
  suffix: string;
  weather: string;
  place: string;
  credit: string;
};

type Cell = { x: number; y: number; on: boolean; since: number; seed: number };

const W = 800;
const H = 480;
const PITCH = 22;
const ROWS = 7;
const TOP = 128;
const RISE_MS = 1400;
const LEAVE_MS = 1900;
const FADE_IN_MS = 1200;

// one string per row, 5 wide
const FONT: Record<string, string> = {
  '0': '01110 10001 10001 10001 10001 10001 01110',
  '1': '00100 01100 00100 00100 00100 00100 01110',
  '2': '01110 10001 00001 00110 01000 10000 11111',
  '3': '01110 10001 00001 00110 00001 10001 01110',
  '4': '00010 00110 01010 10010 11111 00010 00010',
  '5': '11111 10000 11110 00001 00001 10001 01110',
  '6': '00110 01000 10000 11110 10001 10001 01110',
  '7': '11111 00001 00010 00100 01000 01000 01000',
  '8': '01110 10001 10001 01110 10001 10001 01110',
  '9': '01110 10001 10001 01111 00001 00010 01100',
  A: '01110 10001 10001 11111 10001 10001 10001',
  B: '11110 10001 10001 11110 10001 10001 11110',
  C: '01110 10001 10000 10000 10000 10001 01110',
  D: '11110 10001 10001 10001 10001 10001 11110',
  E: '11111 10000 10000 11110 10000 10000 11111',
  F: '11111 10000 10000 11110 10000 10000 10000',
  G: '01110 10001 10000 10111 10001 10001 01110',
  H: '10001 10001 10001 11111 10001 10001 10001',
  I: '01110 00100 00100 00100 00100 00100 01110',
  J: '00111 00010 00010 00010 00010 10010 01100',
  K: '10001 10010 10100 11000 10100 10010 10001',
  L: '10000 10000 10000 10000 10000 10000 11111',
  M: '10001 11011 10101 10101 10001 10001 10001',
  N: '10001 11001 10101 10011 10001 10001 10001',
  O: '01110 10001 10001 10001 10001 10001 01110',
  P: '11110 10001 10001 11110 10000 10000 10000',
  Q: '01110 10001 10001 10001 10101 10010 01101',
  R: '11110 10001 10001 11110 10100 10010 10001',
  S: '01111 10000 10000 01110 00001 00001 11110',
  T: '11111 00100 00100 00100 00100 00100 00100',
  U: '10001 10001 10001 10001 10001 10001 01110',
  V: '10001 10001 10001 10001 10001 01010 00100',
  W: '10001 10001 10001 10101 10101 11011 10001',
  X: '10001 10001 01010 00100 01010 10001 10001',
  Y: '10001 10001 01010 00100 00100 00100 00100',
  Z: '11111 00001 00010 00100 01000 10000 11111',
  '-': '00000 00000 00000 11111 00000 00000 00000',
  '.': '00000 00000 00000 00000 00000 01100 01100',
  ',': '00000 00000 00000 00000 01100 00100 01000',
  "'": '00100 00100 01000 00000 00000 00000 00000',
  '/': '00001 00001 00010 00100 01000 10000 10000',
  '°': '01100 10010 10010 01100 00000 00000 00000',
  ' ': '00000 00000 00000 00000 00000 00000 00000',
};

const LETTERS: Record<string, string> = { ø: 'o', ł: 'l', đ: 'd', ß: 'ss', æ: 'ae', œ: 'oe', ð: 'd', þ: 'th', ı: 'i' };

/** Uppercase text the pixel font can show, with accents folded away and anything else dropped. */
export function plain(text: string): string {
  return [...text.toLowerCase().replace(/[øłđßæœðþı]/g, c => LETTERS[c])]
    .join('')
    .normalize('NFD')
    .toUpperCase()
    .replace(/[‘’`]/g, "'")
    .split('')
    .filter(c => c in FONT)
    .join('')
    .trim();
}

export function drawText(ctx: CanvasRenderingContext2D, text: string, x: number, y: number, px: number, color: string) {
  ctx.fillStyle = color;
  for (const ch of text) {
    const rows = FONT[ch]?.split(' ') ?? [];
    rows.forEach((row, r) => {
      for (let c = 0; c < 5; c++) if (row[c] === '1') ctx.fillRect(x + c * px, y + r * px, px, px);
    });
    x += 6 * px;
  }
}

export const textWidth = (text: string, px: number) => Math.max(0, text.length * 6 - 1) * px;

function sheet(w: number, h: number): [HTMLCanvasElement, CanvasRenderingContext2D] {
  const canvas = document.createElement('canvas');
  canvas.width = w;
  canvas.height = h;
  return [canvas, canvas.getContext('2d')!];
}

const BUBBLE = [
  '...ooooo...',
  '.oobbbbboo.',
  '.obbbbbbbo.',
  'obwwbbbbbbo',
  'obwwbbbbbbo',
  'obbbbbbbbbo',
  'obbbbbbbbbo',
  'obbbbbbbblo',
  '.obbbbbllo.',
  '.oobbbbloo.',
  '...ooooo...',
];
const INK: Record<string, string> = { o: '#0b86c4', b: '#19c8f5', l: '#8ff0ff', w: '#ffffff' };

function bubbleSprite(): HTMLCanvasElement {
  const [canvas, ctx] = sheet(PITCH, PITCH);
  BUBBLE.forEach((row, y) =>
    [...row].forEach((c, x) => {
      if (c === '.') return;
      ctx.fillStyle = INK[c];
      ctx.fillRect(x * 2, y * 2, 2, 2);
    }),
  );
  return canvas;
}

const easeOut = (t: number) => 1 - (1 - t) ** 3;
const noise = (n: number) => {
  const s = Math.sin(n * 127.1) * 43758.5453;
  return s - Math.floor(s);
};

/** Draws over a finished tank frame and keeps nothing in it, so the tank never knows the clock is there. */
export class BubbleClock {
  private bubble = bubbleSprite();
  private captions = sheet(W, H - 300);
  private captionKey = '';
  private cells = new Map<string, Cell>();
  private time = '';
  private shownAt = 0;

  show(now: number) {
    this.shownAt = now;
    this.cells.clear();
    this.time = '';
  }

  draw(ctx: CanvasRenderingContext2D, now: number, face: ClockFace) {
    if (face.time !== this.time) this.layout(face.time, now);
    const fade = Math.min(1, Math.max(0, (now - this.shownAt) / FADE_IN_MS));

    ctx.save();
    ctx.globalAlpha = 1;
    ctx.fillStyle = `rgba(0, 8, 14, ${0.58 * fade})`;
    ctx.fillRect(0, 0, W, H);

    for (const [key, cell] of this.cells) {
      const age = now - cell.since - cell.seed * 700;
      let { x, y } = cell;
      if (cell.on) {
        if (age <= 0) continue;
        const t = Math.min(1, age / RISE_MS);
        y += (1 - easeOut(t)) * 150;
        x += Math.sin(t * 7 + cell.seed * 6) * (1 - t) * 12;
        ctx.globalAlpha = Math.min(1, t * 2.5);
      } else {
        const t = Math.max(0, age / LEAVE_MS);
        if (t >= 1) {
          this.cells.delete(key);
          continue;
        }
        y -= t * t * 170;
        x += Math.sin(t * 8 + cell.seed * 6) * t * 14;
        ctx.globalAlpha = 1 - t;
      }
      y += Math.sin(now / 900 + cell.seed * 6.3) * 1.5;
      ctx.drawImage(this.bubble, Math.round(x), Math.round(y));
    }

    ctx.globalAlpha = fade;
    this.drawCaptions(face);
    ctx.drawImage(this.captions[0], 0, 300);
    ctx.restore();
  }

  private layout(time: string, now: number) {
    // a colon takes one column, a digit five, and each is followed by a gap
    const cols = [...time].reduce((n, ch) => n + (ch === ':' ? 2 : 6), -1);
    let left = Math.round((W - cols * PITCH) / 2);
    const want = new Map<string, { x: number; y: number }>();
    for (const ch of time) {
      const rows = ch === ':' ? ['0', '0', '1', '0', '1', '0', '0'] : FONT[ch].split(' ');
      for (let r = 0; r < ROWS; r++)
        for (let c = 0; c < rows[r].length; c++)
          if (rows[r][c] === '1') {
            const x = left + c * PITCH;
            const y = TOP + r * PITCH;
            want.set(`${x},${y}`, { x, y });
          }
      left += (ch === ':' ? 2 : 6) * PITCH;
    }
    for (const [key, cell] of [...this.cells]) {
      if (!cell.on || want.has(key)) continue;
      this.cells.delete(key);
      this.cells.set(`${key},${now}`, { ...cell, on: false, since: now });
    }
    for (const [key, { x, y }] of want)
      if (!this.cells.has(key)) this.cells.set(key, { x, y, on: true, since: now, seed: noise(x * 3 + y * 7) });
    this.time = time;
  }

  private drawCaptions(face: ClockFace) {
    const key = [face.suffix, face.weather, face.place, face.credit].join('\n');
    if (key === this.captionKey) return;
    this.captionKey = key;
    const [canvas, ctx] = this.captions;
    ctx.clearRect(0, 0, canvas.width, canvas.height);
    const centred = (text: string, y: number, px: number, color: string) =>
      drawText(ctx, text, Math.round((W - textWidth(text, px)) / 2), y, px, color);
    centred(face.suffix, 0, 3, '#a4dcee');
    centred(face.weather, 40, 4, '#ffffff');
    centred(face.place, 84, 2, '#a4dcee');
    if (face.credit) drawText(ctx, face.credit, W - textWidth(face.credit, 1) - 12, canvas.height - 16, 1, '#7fa9b8');
  }
}
