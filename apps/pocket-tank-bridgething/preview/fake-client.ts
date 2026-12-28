// stands in for @bridgething/client so the whole app runs with a throwaway tank and no Car Thing
const params = new URLSearchParams(location.search);
const store = new Map<string, string>();
const config: Record<string, string> = {
  clock_on: params.get('on') ?? 'true',
  preset_1: params.get('preset') ?? 'feed',
  clock_delay: params.get('delay') ?? '0.1',
  clock_custom: params.get('custom') ?? '15',
  weather_unit: params.get('unit') ?? 'C',
};
const place = { name: 'London', area: 'England', country: 'United Kingdom', latitude: 51.51, longitude: -0.13 };
const never = () => () => undefined;
const ok = (response: unknown) => Promise.resolve({ ok: true, response });
const time = () => ({
  time: { tzIana: 'UTC', locale: 'en', wallClockUnixS: Date.now() / 1000, utcOffsetMinutes: 0, dstOffsetMinutes: 0 },
});
const listeners = new Set<(c: { key: string; value: string }) => void>();
Object.assign(window, {
  setConfig: (key: string, value: string) => listeners.forEach(f => f({ key, value })),
});

export class BridgethingClient {
  connectionState = 'open';
  on = never;
  time = { get: () => ok(time()), onChanged: never };
  config = {
    list: () => ok({ entries: Object.entries(config).map(([key, value]) => ({ key, value })) }),
    onChanged: (f: (c: { key: string; value: string }) => void) => {
      listeners.add(f);
      return () => listeners.delete(f);
    },
  };
  doc = {
    get: () => ok({ value: JSON.stringify(place) }),
    onChanged: never,
  };
  store = {
    get: ({ key }: { key: string }) => ok({ value: store.get(key) ?? null }),
    put: ({ key, value }: { key: string; value: string }) => ok(store.set(key, value) && {}),
  };
  hardware = {
    stateGet: () => Promise.resolve({ ok: false }),
    onBrightnessChanged: never,
    displaySetMode: () => ok({}),
    displaySetLevel: () => ok({}),
  };
  net = {
    fetch: async ({ request }: { request: { url: string } }) => {
      if (params.has('offline')) return { ok: false };
      const res = await fetch(request.url);
      return ok({ response: { status: res.status, headers: [], body: new Uint8Array(await res.arrayBuffer()) } });
    },
  };
}
