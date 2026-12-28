import { settings } from '@bridgething/client/settings';
import { useEffect, useRef, useState } from 'react';
import { parsePlace, PLACE_DOC, placeDetail, readPlaces, searchUrl, type Place } from '../src/place';

const TYPING_MS = 450;

// the page on the device itself has no host fetch, and this server allows any origin
async function search(query: string): Promise<Place[]> {
  // the server matches bare names only
  const url = searchUrl(query.split(',')[0].trim());
  const res = await settings.fetch(url, { timeoutMs: 12_000 }).catch(() => fetch(url));
  if (!res.ok) throw new Error(`search answered ${res.status}`);
  return readPlaces(await res.json());
}

export function PlacePicker() {
  const [chosen, setChosen] = useState<Place | null>(null);
  const [query, setQuery] = useState('');
  const [found, setFound] = useState<Place[]>([]);
  const [note, setNote] = useState('');
  const latest = useRef(0);

  useEffect(() => {
    const load = () =>
      settings.doc
        .get(PLACE_DOC)
        .then(({ value }) => setChosen(parsePlace(value)))
        .catch(() => setNote('Could not read the saved place.'));
    void load();
    return settings.onRefresh(() => void load());
  }, []);

  useEffect(() => {
    const turn = ++latest.current;
    const text = query.trim();
    setFound([]);
    setNote('');
    if (text.length < 2) return;
    const timer = setTimeout(async () => {
      setNote('Searching…');
      try {
        const places = await search(text);
        if (turn !== latest.current) return;
        setFound(places);
        setNote(places.length ? '' : 'No match. Try just the town name.');
      } catch {
        if (turn === latest.current) setNote('Could not search. Check your connection.');
      }
    }, TYPING_MS);
    return () => clearTimeout(timer);
  }, [query]);

  async function save(place: Place | null) {
    try {
      if (place) await settings.doc.set(PLACE_DOC, JSON.stringify(place));
      else await settings.doc.delete(PLACE_DOC);
      setChosen(place);
      setQuery('');
    } catch {
      setNote('Could not save. Is the Car Thing connected?');
    }
  }

  return (
    <div className="bt-field">
      <div className="bt-head">
        <label className="bt-label" htmlFor="place-search">
          Weather place
        </label>
        {chosen && (
          <button type="button" className="bt-reset" onClick={() => save(null)}>
            remove
          </button>
        )}
      </div>
      <p className="place-chosen">
        {chosen ? (
          <>
            {chosen.name} <span>{placeDetail(chosen)}</span>
          </>
        ) : (
          'none chosen'
        )}
      </p>
      <input
        id="place-search"
        className="bt-input"
        type="search"
        value={query}
        placeholder={chosen ? 'Search to change it' : 'Search for a town or city'}
        autoComplete="off"
        autoCorrect="off"
        spellCheck={false}
        onChange={ev => setQuery(ev.currentTarget.value)}
      />
      {found.length > 0 && (
        <div className="place-list">
          {found.map(p => (
            <button type="button" key={`${p.latitude},${p.longitude}`} onClick={() => save(p)}>
              {p.name} <span>{placeDetail(p)}</span>
            </button>
          ))}
        </div>
      )}
      {note && <p className="bt-note">{note}</p>}
    </div>
  );
}
