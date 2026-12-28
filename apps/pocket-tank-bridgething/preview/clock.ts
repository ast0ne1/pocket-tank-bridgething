import { clockFace, clockText } from '../src/ambient';
import { BubbleClock } from '../src/clock';
import tankUrl from '../screenshots/1-tank.png';

const field = (id: string) => document.getElementById(id) as HTMLInputElement;
const ctx = (document.getElementById('tank') as HTMLCanvasElement).getContext('2d', { alpha: false })!;
const tank = new Image();
tank.src = tankUrl;
await tank.decode();

const clock = new BubbleClock();
clock.show(performance.now());

field('next').onclick = () => {
  const [h, m] = field('time').value.split(':').map(Number);
  const total = (h * 60 + m + 1) % 1440;
  field('time').value = [Math.floor(total / 60), total % 60].map(n => String(n).padStart(2, '0')).join(':');
};
field('replay').onclick = () => clock.show(performance.now());

const utc = { tzIana: 'UTC', locale: null, wallClockUnixS: 1, utcOffsetMinutes: 0, dstOffsetMinutes: 0 };
const loop = (now: number) => {
  ctx.drawImage(tank, 0, 0);
  const at = Date.parse(`2026-01-01T${field('time').value || '00:00'}:00Z`);
  const text = clockText(utc, at, field('twelve').checked ? '12' : '24');
  const celsius = Number(field('celsius').value);
  const place = field('place').value;
  const weather = { state: 'ok', celsius, condition: 'PARTLY CLOUDY', place } as const;
  clock.draw(
    ctx,
    now,
    clockFace(text, field('weather').checked ? weather : { state: 'none' }, field('fahrenheit').checked ? 'F' : 'C'),
  );
  requestAnimationFrame(loop);
};
requestAnimationFrame(loop);
