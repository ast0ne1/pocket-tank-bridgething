export const PLACE_DOC = 'weather_place';

export type Place = { name: string; area: string; country: string; latitude: number; longitude: number };

type Found = {
  name: string;
  latitude: number;
  longitude: number;
  country?: string;
  admin1?: string;
  admin2?: string;
};

export function parsePlace(json: string | null): Place | null {
  try {
    const p = JSON.parse(json ?? 'null') as Place | null;
    return p && typeof p.name === 'string' && Number.isFinite(p.latitude) && Number.isFinite(p.longitude) ? p : null;
  } catch {
    return null;
  }
}

export const placeDetail = (p: Place) => [p.area, p.country].filter(Boolean).join(', ');

export const searchUrl = (query: string) =>
  `https://geocoding-api.open-meteo.com/v1/search?count=8&language=en&format=json&name=${encodeURIComponent(query)}`;

export function readPlaces(reply: unknown): Place[] {
  const found = (reply as { results?: Found[] }).results ?? [];
  const same = (a: Found, b: Found) => a.name === b.name && a.admin1 === b.admin1 && a.country === b.country;
  return found.map(p => {
    const twin = found.some(q => q !== p && same(p, q));
    return {
      name: p.name,
      area: [twin && p.admin2, p.admin1 !== p.name && p.admin1].filter(Boolean).join(', '),
      country: p.country ?? '',
      latitude: p.latitude,
      longitude: p.longitude,
    };
  });
}
