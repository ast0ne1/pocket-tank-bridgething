import type { BridgethingClient } from '@bridgething/client';
import type { Place } from './place';

type Current = { current?: { temperature_2m?: number; weather_code?: number } };

export type Weather = { state: 'none' } | { state: 'ok'; celsius: number; condition: string; place: string };

export type GetJson = (url: string) => Promise<unknown>;

const FRESH_MS = 20 * 60_000;
const RETRY_MS = 2 * 60_000;
const KEEP_MS = 3 * 3600_000;

export function condition(code: number): string {
  if (code === 0) return 'CLEAR';
  if (code === 1) return 'MOSTLY CLEAR';
  if (code === 2) return 'PARTLY CLOUDY';
  if (code === 3) return 'CLOUDY';
  if (code === 45 || code === 48) return 'FOG';
  if (code >= 51 && code <= 57) return 'DRIZZLE';
  if ((code >= 61 && code <= 67) || (code >= 80 && code <= 82)) return 'RAIN';
  if ((code >= 71 && code <= 77) || code === 85 || code === 86) return 'SNOW';
  if (code >= 95 && code <= 99) return 'STORM';
  return '';
}

export function phoneJson(client: BridgethingClient): GetJson {
  return async url => {
    const request = { url, method: 'GET' as const, headers: [], timeoutMs: 15_000, redirect: 'follow' as const };
    const res = await client.net.fetch({ request }, { timeoutMs: 20_000 });
    if (!res.ok) throw new Error('no connection');
    const { status, body } = res.response.response;
    if (status !== 200) throw new Error(`status ${status}`);
    return JSON.parse(new TextDecoder().decode(new Uint8Array(body)));
  };
}

export class WeatherWatch {
  private place: Place | null = null;
  private value: Weather = { state: 'none' };
  private fetchedAt = -Infinity;
  private triedAt = -Infinity;
  private busy = false;

  constructor(private getJson: GetJson) {}

  /** No place turns the weather off. */
  setPlace(next: Place | null) {
    if (next?.latitude === this.place?.latitude && next?.longitude === this.place?.longitude) return;
    this.place = next;
    this.value = { state: 'none' };
    this.fetchedAt = this.triedAt = -Infinity;
  }

  read(now: number): Weather {
    if (now - this.fetchedAt > KEEP_MS) return { state: 'none' };
    return this.value;
  }

  /** Cheap to call every frame: it only asks when the last answer is old. */
  poll(now: number) {
    if (!this.place || this.busy || now - this.fetchedAt < FRESH_MS || now - this.triedAt < RETRY_MS) return;
    this.triedAt = now;
    this.busy = true;
    this.refresh(this.place, now)
      .catch(() => undefined)
      .finally(() => (this.busy = false));
  }

  private async refresh(place: Place, now: number) {
    const at = `latitude=${place.latitude.toFixed(2)}&longitude=${place.longitude.toFixed(2)}`;
    const url = `https://api.open-meteo.com/v1/forecast?${at}&current=temperature_2m,weather_code&temperature_unit=celsius`;
    const { current } = (await this.getJson(url)) as Current;
    if (place !== this.place || typeof current?.temperature_2m !== 'number') return;
    this.value = {
      state: 'ok',
      celsius: current.temperature_2m,
      condition: condition(current.weather_code ?? -1),
      place: [place.name, place.country].filter(Boolean).join(', '),
    };
    this.fetchedAt = now;
  }
}
