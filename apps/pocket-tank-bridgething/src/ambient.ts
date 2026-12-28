import type { BridgethingClient } from '@bridgething/client';
import { BubbleClock, plain, type ClockFace } from './clock';
import { parsePlace, type Place } from './place';
import { phoneJson, WeatherWatch, type Weather } from './weather';

type TimeInfo = Parameters<Parameters<BridgethingClient['time']['onChanged']>[0]>[0]['time'];

const DEFAULTS: Record<string, string> = {
  clock_on: 'false',
  clock_delay: '5',
  clock_custom: '15',
  clock_hours: '24',
  weather_on: 'true',
  weather_unit: 'C',
};

// a dial turn or a double tap arrives as several events: the whole gesture belongs to the wake
const WAKE_GUARD_MS = 400;

export function clockText(info: TimeInfo | null, unixMs: number, hours: string): { time: string; suffix: string } {
  if (!info) return { time: '--:--', suffix: '' };
  let h: number;
  let m: number;
  try {
    if (!info.tzIana) throw new Error('no zone');
    const parts = new Intl.DateTimeFormat('en-GB', {
      timeZone: info.tzIana,
      hour: '2-digit',
      minute: '2-digit',
      hourCycle: 'h23',
    }).formatToParts(unixMs);
    h = Number(parts.find(p => p.type === 'hour')?.value);
    m = Number(parts.find(p => p.type === 'minute')?.value);
  } catch {
    const shifted = new Date(unixMs + ((info.utcOffsetMinutes ?? 0) + (info.dstOffsetMinutes ?? 0)) * 60_000);
    h = shifted.getUTCHours();
    m = shifted.getUTCMinutes();
  }
  const mm = String(m).padStart(2, '0');
  if (hours === '12') return { time: `${h % 12 || 12}:${mm}`, suffix: h < 12 ? 'AM' : 'PM' };
  return { time: `${String(h).padStart(2, '0')}:${mm}`, suffix: '' };
}

export function clockFace(clock: { time: string; suffix: string }, weather: Weather, unit: string): ClockFace {
  if (weather.state === 'none') return { ...clock, weather: '', place: '', credit: '' };
  // rounding a hair below zero gives -0
  const degrees = Math.round(unit === 'F' ? weather.celsius * 1.8 + 32 : weather.celsius) || 0;
  return {
    ...clock,
    weather: `${degrees}°${unit} ${weather.condition}`.trim(),
    place: plain(weather.place).slice(0, 40),
    credit: 'WEATHER BY OPEN-METEO.COM',
  };
}

export function waitMs(values: Record<string, string>): number {
  const minutes = Number(values.clock_delay === 'custom' ? values.clock_custom : values.clock_delay);
  return (minutes > 0 ? minutes : Number(DEFAULTS.clock_delay)) * 60_000;
}

export class Ambient {
  private values = { ...DEFAULTS };
  private clock = new BubbleClock();
  private weather: WeatherWatch;
  private place: Place | null = null;
  private info: TimeInfo | null = null;
  private infoAt = 0;
  private minute = -1;
  private text = { time: '--:--', suffix: '' };
  private lastInput = performance.now();
  private wokeAt = -Infinity;
  private active = false;
  private called = false;

  constructor(client: BridgethingClient) {
    this.weather = new WeatherWatch(phoneJson(client));
  }

  load(entries: { key: string; value: string }[]) {
    this.values = { ...DEFAULTS };
    for (const { key, value } of entries) if (key in DEFAULTS) this.values[key] = value;
    this.applied();
  }

  set(key: string, value: string | null) {
    if (!(key in DEFAULTS)) return;
    const waited = waitMs(this.values);
    const wasOn = this.values.clock_on;
    this.values[key] = value ?? DEFAULTS[key];
    // the tank may have been idle for longer than a new wait, and the clock would jump out at once
    if (waitMs(this.values) !== waited || this.values.clock_on !== wasOn) this.reset();
    this.applied();
  }

  setPlace(json: string | null) {
    this.place = parsePlace(json);
    this.applied();
  }

  setTime(info: TimeInfo) {
    if (!info.wallClockUnixS) return;
    this.info = info;
    this.infoAt = performance.now();
    this.minute = -1;
  }

  /** Call on every input. True means the input only woke the tank and must go no further. */
  input(): boolean {
    const now = performance.now();
    this.lastInput = now;
    if (this.active) {
      this.active = this.called = false;
      this.wokeAt = now;
      return true;
    }
    return now - this.wokeAt < WAKE_GUARD_MS;
  }

  /** Shows the clock now, whether or not it comes up by itself. */
  call() {
    this.called = true;
  }

  reset() {
    this.active = this.called = false;
    this.lastInput = performance.now();
  }

  draw(ctx: CanvasRenderingContext2D, now: number, pageOpen: boolean) {
    const due = now - this.lastInput >= waitMs(this.values);
    if (pageOpen) this.called = false;
    const active = !pageOpen && (this.called || (this.values.clock_on === 'true' && due));
    if (active && !this.active) this.clock.show(now);
    this.active = active;
    if (!active) return;
    this.weather.poll(now);
    this.clock.draw(ctx, now, clockFace(this.readTime(), this.weather.read(now), this.values.weather_unit));
  }

  private applied() {
    this.weather.setPlace(this.values.weather_on === 'true' ? this.place : null);
    this.minute = -1;
  }

  private readTime() {
    const unixMs = this.info ? this.info.wallClockUnixS! * 1000 + performance.now() - this.infoAt : 0;
    const minute = Math.floor(unixMs / 60_000);
    if (minute !== this.minute) {
      this.minute = minute;
      this.text = clockText(this.info, unixMs, this.values.clock_hours);
    }
    return this.text;
  }
}
