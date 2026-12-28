import type { BridgethingClient } from '@bridgething/client';

type Place = { name: string; latitude: number; longitude: number };
type Found = Place & { country?: string; country_code?: string; admin1?: string };
type Current = { current?: { temperature_2m?: number; weather_code?: number } };

export type Weather =
  { state: 'none' } | { state: 'unknown-place' } | { state: 'ok'; celsius: number; condition: string; place: string };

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

/** The search takes a bare name only, so anything after a comma picks between places that share it. */
export function choosePlace(found: Found[], hint: string): Place | null {
  const want = hint.trim().toLowerCase();
  if (!want) return found[0] ?? null;
  const fields = (p: Found) => [p.country_code, p.country, p.admin1].map(v => v?.toLowerCase() ?? '');
  return (
    found.find(p => fields(p).includes(want)) ??
    (want.length > 2 ? found.find(p => fields(p).some(v => v.startsWith(want))) : undefined) ??
    null
  );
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
  private query = '';
  private place: Place | null = null;
  private value: Weather = { state: 'none' };
  private fetchedAt = -Infinity;
  private triedAt = -Infinity;
  private busy = false;

  constructor(private getJson: GetJson) {}

  /** An empty query turns the weather off. */
  setPlace(query: string) {
    const next = query.trim();
    if (next === this.query) return;
    this.query = next;
    this.place = null;
    this.value = { state: 'none' };
    this.fetchedAt = this.triedAt = -Infinity;
  }

  read(now: number): Weather {
    if (this.value.state === 'ok' && now - this.fetchedAt > KEEP_MS) return { state: 'none' };
    return this.value;
  }

  /** Cheap to call every frame: it only asks when the last answer is old. */
  poll(now: number) {
    if (!this.query || this.busy || now - this.fetchedAt < FRESH_MS || now - this.triedAt < RETRY_MS) return;
    this.triedAt = now;
    this.busy = true;
    this.refresh(this.query, now)
      .catch(() => undefined)
      .finally(() => (this.busy = false));
  }

  private async refresh(query: string, now: number) {
    const [name, ...rest] = query.split(',');
    if (!this.place) {
      const url = `https://geocoding-api.open-meteo.com/v1/search?count=20&language=en&format=json&name=${encodeURIComponent(name.trim())}`;
      const found = ((await this.getJson(url)) as { results?: Found[] }).results ?? [];
      if (query !== this.query) return;
      this.place = choosePlace(found, rest.join(','));
      if (!this.place) {
        this.value = { state: 'unknown-place' };
        this.fetchedAt = now;
        return;
      }
    }
    const { latitude, longitude, name: place } = this.place;
    const url = `https://api.open-meteo.com/v1/forecast?latitude=${latitude.toFixed(2)}&longitude=${longitude.toFixed(2)}&current=temperature_2m,weather_code&temperature_unit=celsius`;
    const { current } = (await this.getJson(url)) as Current;
    if (query !== this.query || typeof current?.temperature_2m !== 'number') return;
    this.value = {
      state: 'ok',
      celsius: current.temperature_2m,
      condition: condition(current.weather_code ?? -1),
      place,
    };
    this.fetchedAt = now;
  }
}
