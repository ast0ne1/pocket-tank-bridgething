import { ConfigForm, closeSettings, type ConfigFormHandle } from '@bridgething/client/form';
import { useRef, useState } from 'react';
import { createRoot } from 'react-dom/client';
import { PlacePicker } from './PlacePicker';
import './style.css';

function Settings() {
  const form = useRef<ConfigFormHandle>(null);
  const [status, setStatus] = useState('');
  const [custom, setCustom] = useState(false);

  async function close() {
    try {
      await closeSettings(form.current);
    } catch (err) {
      setStatus(err instanceof Error ? err.message : String(err));
    }
  }

  return (
    <main data-custom={custom}>
      <ConfigForm
        ref={form}
        onChange={values => {
          setStatus('');
          setCustom(values.clock_delay === 'custom');
        }}
      />
      <PlacePicker />
      <p className="hint">
        Feed, tank light and bubble clock work while the tank is showing. A page button opens its page and closes it on
        a second press. The dial always chooses, its click opens, and Back closes.
      </p>
      <p className="hint">
        By touch: tap the surface to feed, hold a still finger and the fish that trust you swim over, tap twice for the
        light. The sponge wipes algae and the scissors trim grass.
      </p>
      <p className="hint">
        The clock waits while a page is open. A preset set to bubble clock shows it at once, even with the clock turned
        off above. The search and the chosen place are sent to Open-Meteo.com, which supplies the weather (CC BY 4.0).
        With no place chosen the clock shows the time alone.
      </p>
      {status && (
        <p className="hint" data-tone="err">
          {status}
        </p>
      )}
      <button type="button" className="done" onClick={close}>
        Done
      </button>
      <p className="hint">
        Pocket Tank is by StratoBuilds. Free for noncommercial use at pocketank.com. Required Notice: Copyright (c) 2026
        Strato Doumanis.
      </p>
    </main>
  );
}

createRoot(document.getElementById('root')!).render(<Settings />);
