import { BridgethingClient } from '@bridgething/client';
import { useEffect, useMemo, useRef, useState } from 'react';
import { Ambient } from './ambient';
import { Buttons, CLICK, CLOCK } from './buttons';
import { daemonUrl } from './daemon';
import { PLACE_DOC } from './place';
import { blitTank, bootTank, persistTank, type TankModule } from './tank';

function canvasPoint(canvas: HTMLCanvasElement, ev: PointerEvent): { x: number; y: number } {
  const r = canvas.getBoundingClientRect();
  const x = ((ev.clientX - r.left) / r.width) * canvas.width;
  const y = ((ev.clientY - r.top) / r.height) * canvas.height;
  return {
    x: Math.max(0, Math.min(canvas.width - 1, x)),
    y: Math.max(0, Math.min(canvas.height - 1, y)),
  };
}

const AUTO_BRIGHTNESS = 200;

type BrightnessState = Parameters<Parameters<BridgethingClient['hardware']['onBrightnessChanged']>[0]>[0];

export default function App() {
  const client = useMemo(() => new BridgethingClient({ url: daemonUrl() }), []);
  const canvasRef = useRef<HTMLCanvasElement>(null);
  const tankRef = useRef<TankModule | null>(null);
  const [status, setStatus] = useState('filling the tank…');
  const [error, setError] = useState<string | null>(null);

  useEffect(() => {
    let gone = false;
    let raf = 0;
    let last = performance.now();
    let saveAt = last + 30_000;
    let sleeping = false;

    const canvas = canvasRef.current;
    if (!canvas) return;
    const ctx = canvas.getContext('2d', { alpha: false });
    if (!ctx) {
      setError('canvas unavailable');
      return;
    }
    ctx.imageSmoothingEnabled = false;

    const wallClock = async () => {
      const res = await client.time.get({ timeoutMs: 3000 });
      return res.ok ? res.response.time.wallClockUnixS : null;
    };
    const ambient = new Ambient(client);
    const loadTime = async () => {
      const res = await client.time.get({ timeoutMs: 3000 });
      if (res.ok) ambient.setTime(res.response.time);
    };
    const offTime = client.time.onChanged(({ time }) => {
      ambient.setTime(time);
      if (time.wallClockUnixS) tankRef.current?._pt_set_unix(time.wallClockUnixS);
    });

    const buttons = new Buttons();
    const loadButtons = async () => {
      const res = await client.config.list();
      if (!res.ok) return;
      buttons.load(res.response.entries);
      ambient.load(res.response.entries);
    };
    const offConfig = client.config.onChanged(({ key, value }) => {
      buttons.set(key, value);
      ambient.set(key, value);
    });
    const loadPlace = async () => {
      const res = await client.doc.get({ key: PLACE_DOC });
      if (res.ok) ambient.setPlace(res.response.value);
    };
    const offPlace = client.doc.onChanged(({ key, value }) => {
      if (key === PLACE_DOC) ambient.setPlace(value);
    });
    let manual = false;
    let screenPct = 0;
    const showBrightness = (b: BrightnessState) => {
      manual = b.mode === 'manual';
      if (b.dimmed) return;
      screenPct = Math.round((manual ? b.level : b.effectiveLevel) * 100);
      tankRef.current?._pt_set_brightness(screenPct, manual ? 0 : 1);
    };
    const loadBrightness = async () => {
      const res = await client.hardware.stateGet();
      if (res.ok) showBrightness(res.response.state.brightness);
    };
    const setBrightness = async (pct: number) => {
      if (pct === AUTO_BRIGHTNESS) {
        manual = false;
        await client.hardware.displaySetMode({ mode: 'auto' });
        setTimeout(() => loadBrightness().catch(() => undefined), 600);
        return;
      }
      // the daemon refuses a level while the light sensor has the screen
      if (!manual) {
        manual = true;
        await client.hardware.displaySetMode({ mode: 'manual' });
      }
      await client.hardware.displaySetLevel({ level: pct / 100 });
    };
    const offBrightness = client.hardware.onBrightnessChanged(showBrightness);
    const load = () => {
      loadTime().catch(() => undefined);
      loadButtons().catch(() => undefined);
      loadPlace().catch(() => undefined);
      loadBrightness().catch(() => undefined);
    };
    const offOpen = client.on(ev => {
      if (ev.type === 'open') load();
    });
    if (client.connectionState === 'open') load();

    let fingerDown = false;
    let pressSeen = false;
    let releaseAfterTick = false;
    let lastX = 0;
    let lastY = 0;

    const onPointer = (down: boolean, ev: PointerEvent) => {
      const tank = tankRef.current;
      if (!tank || sleeping) return;
      const p = canvasPoint(canvas, ev);
      lastX = Math.round(p.x);
      lastY = Math.round(p.y);
      if (down) {
        fingerDown = true;
        pressSeen = false;
        releaseAfterTick = false;
        tank._pt_touch(1, lastX, lastY);
      } else if (fingerDown) {
        fingerDown = false;
        releaseAfterTick = true;
      }
    };

    const down = (ev: PointerEvent) => {
      if (ambient.input()) return;
      try {
        canvas.setPointerCapture(ev.pointerId);
      } catch {
        /* synthetic events may not capture */
      }
      onPointer(true, ev);
    };
    const move = (ev: PointerEvent) => {
      if (!fingerDown) return;
      ambient.input();
      const tank = tankRef.current;
      if (!tank || sleeping) return;
      const p = canvasPoint(canvas, ev);
      lastX = Math.round(p.x);
      lastY = Math.round(p.y);
      tank._pt_touch(1, lastX, lastY);
    };
    const up = (ev: PointerEvent) => onPointer(false, ev);

    canvas.addEventListener('pointerdown', down);
    canvas.addEventListener('pointermove', move);
    canvas.addEventListener('pointerup', up);
    canvas.addEventListener('pointercancel', up);

    const onKey = (ev: KeyboardEvent) => {
      const waking = ev.type === 'keydown' && !ev.repeat && ambient.input();
      const action = buttons.action(ev.key);
      if (!action) return;
      ev.preventDefault();
      if (waking) return;
      if (ev.repeat) return;
      if (action === CLOCK) {
        if (ev.type === 'keydown') ambient.call();
        return;
      }
      if (ev.type === 'keydown') tankRef.current?._pt_key(action, 1);
      else if (action === CLICK) tankRef.current?._pt_key(action, 0);
    };
    const onWheel = (ev: WheelEvent) => {
      ev.preventDefault();
      if (ambient.input()) return;
      if (ev.deltaX) tankRef.current?._pt_dial(buttons.dial(ev.deltaX));
    };
    window.addEventListener('keydown', onKey);
    window.addEventListener('keyup', onKey);
    window.addEventListener('wheel', onWheel, { passive: false });

    const sleep = (on: boolean) => {
      const tank = tankRef.current;
      if (!tank || sleeping === on) return;
      sleeping = on;
      ambient.reset();
      tank._pt_sleep(on ? 1 : 0);
      if (!on) return;
      persistTank(tank, true).catch(() => undefined);
      setTimeout(() => {
        if (sleeping) persistTank(tank).catch(() => undefined);
      }, 1000);
    };

    const onVis = () => sleep(document.hidden);
    document.addEventListener('visibilitychange', onVis);
    const onHide = () => sleep(true);
    window.addEventListener('pagehide', onHide);

    (async () => {
      try {
        const tank = await bootTank(client, wallClock().catch(() => null));
        if (gone) return;
        tankRef.current = tank;
        if (screenPct) tank._pt_set_brightness(screenPct, manual ? 0 : 1);
        setStatus('');
        const loop = (now: number) => {
          if (gone) return;
          const dt = Math.min(0.1, Math.max(0.001, (now - last) / 1000));
          last = now;
          if (!sleeping) {
            tank._pt_tick(dt);
            const pct = tank._pt_take_brightness();
            if (pct >= 0) setBrightness(pct).catch(() => undefined);
            if (fingerDown) pressSeen = true;
            if (releaseAfterTick && pressSeen) {
              tank._pt_touch(0, lastX, lastY);
              releaseAfterTick = false;
              pressSeen = false;
            }
            blitTank(tank, ctx);
            ambient.draw(ctx, now, tank._pt_page_open() === 1);
          }
          if (!sleeping && now >= saveAt) {
            persistTank(tank).catch(() => undefined);
            saveAt = now + 30_000;
          }
          raf = requestAnimationFrame(loop);
        };
        raf = requestAnimationFrame(loop);
      } catch (err) {
        if (!gone) setError(err instanceof Error ? err.message : String(err));
      }
    })();

    return () => {
      gone = true;
      cancelAnimationFrame(raf);
      canvas.removeEventListener('pointerdown', down);
      canvas.removeEventListener('pointermove', move);
      canvas.removeEventListener('pointerup', up);
      canvas.removeEventListener('pointercancel', up);
      document.removeEventListener('visibilitychange', onVis);
      window.removeEventListener('pagehide', onHide);
      window.removeEventListener('keydown', onKey);
      window.removeEventListener('keyup', onKey);
      window.removeEventListener('wheel', onWheel);
      offTime();
      offConfig();
      offPlace();
      offOpen();
      offBrightness();
      const tank = tankRef.current;
      if (tank) persistTank(tank, true).catch(() => undefined);
    };
  }, [client]);

  return (
    <div className="relative h-full w-full bg-black">
      <canvas ref={canvasRef} width={800} height={480} className="block h-full w-full touch-none" />
      {(status || error) && (
        <div className="pointer-events-none absolute inset-0 grid place-items-center bg-black/70 font-mono text-sm text-white">
          {error ?? status}
        </div>
      )}
    </div>
  );
}
