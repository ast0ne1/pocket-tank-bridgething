let mod = null;

self.onmessage = async (ev) => {
  const msg = ev.data;
  try {
    if (msg.type === 'load') {
      importScripts('./advisor.js');
      mod = await createAdvisor();
      const [modelBuf, tokBuf] = await Promise.all([
        fetch(msg.model).then((r) => {
          if (!r.ok) throw new Error('model');
          return r.arrayBuffer();
        }),
        fetch(msg.tok).then((r) => {
          if (!r.ok) throw new Error('tokenizer');
          return r.arrayBuffer();
        }),
      ]);
      const model = new Uint8Array(modelBuf);
      const tok = new Uint8Array(tokBuf);
      const modelPtr = mod._malloc(model.length);
      const tokPtr = mod._malloc(tok.length);
      if (!modelPtr || !tokPtr) throw new Error('oom');
      mod.HEAPU8.set(model, modelPtr);
      mod.HEAPU8.set(tok, tokPtr);
      const ok = mod._aw_init(modelPtr, model.length, tokPtr, tok.length);
      mod._free(tokPtr);
      self.postMessage({ type: 'ready', ok: !!ok, schema: ok ? mod._aw_schema() : 0 });
      return;
    }
    if (msg.type === 'infer') {
      const bytes = new TextEncoder().encode(`${msg.state}\0`);
      const p = mod._malloc(bytes.length);
      if (!p) throw new Error('oom');
      mod.HEAPU8.set(bytes, p);
      mod._aw_infer(p);
      mod._free(p);
      const g = mod._aw_goal() >> 2;
      const h = mod.HEAPF32;
      self.postMessage({
        type: 'goal',
        fish: msg.fish,
        gen: msg.gen,
        id: h[g] | 0,
        urgency: h[g + 1],
        confidence: h[g + 2],
        runner_up: h[g + 3] | 0,
        damaged: !!mod._aw_damaged(),
      });
    }
  } catch (err) {
    if (msg.type === 'load') self.postMessage({ type: 'ready', ok: false });
    else self.postMessage({ type: 'fail', fish: msg.fish, gen: msg.gen });
  }
};
