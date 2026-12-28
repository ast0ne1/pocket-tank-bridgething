// answers the settings page the way the companion app does, from this checkout's manifest and with nothing saved
import manifest from '../public/manifest.json';

const values = new Map<string, string>();
const docs = new Map<string, string>();
const answers: Record<string, (p: { key: string; value: string; url: string }) => unknown> = {
  'doc.get': ({ key }) => ({ key, value: docs.get(key) ?? null }),
  'doc.set': ({ key, value }) => (docs.set(key, value), { key, value }),
  'doc.delete': ({ key }) => (docs.delete(key), { key, value: null }),
  fetch: async ({ url }) => {
    const res = await fetch(url);
    return { status: res.status, headers: [], body: { kind: 'text', data: await res.text() } };
  },
  context: () => ({ webappId: manifest.id, name: manifest.name, version: manifest.version, deviceId: 'preview' }),
  'config.fields': () => manifest.config,
  'config.list': () => [...values].map(([key, value]) => ({ key, value })),
  'config.delete': ({ key }) => (
    values.delete(key),
    { key, value: String(manifest.config.find(f => f.data.key === key)?.data.default) }
  ),
  'config.set': ({ key, value }) => (values.set(key, value), { key, value }),
};
Object.assign(window, {
  ReactNativeWebView: {
    async postMessage(json: string) {
      const { id, verb, payload, epoch } = JSON.parse(json);
      const reply = answers[verb]
        ? { id, ok: true, value: await answers[verb](payload), epoch }
        : { id, ok: false, error: `the preview does not answer ${verb}` };
      setTimeout(() =>
        (window as unknown as { __bridgethingSettingsDeliver: (json: string) => void }).__bridgethingSettingsDeliver(
          JSON.stringify(reply),
        ),
      );
    },
  },
});
await import('../settings/main');
