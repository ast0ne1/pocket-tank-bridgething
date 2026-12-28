export const CLICK = 5;
export const BACK = 6;
export const CLOCK = 100;

const ACTIONS: Record<string, number> = {
  none: 0,
  feed: 1,
  light: 2,
  keeper: 3,
  shop: 4,
  settings: 7,
  visitors: 8,
  tanks: 9,
  clock: CLOCK,
};

const DEFAULTS: Record<string, string> = {
  preset_1: 'feed',
  preset_2: 'light',
  preset_3: 'keeper',
  preset_4: 'shop',
  dial_reversed: 'false',
};

export class Buttons {
  private values = { ...DEFAULTS };

  load(entries: { key: string; value: string }[]) {
    this.values = { ...DEFAULTS };
    for (const { key, value } of entries) this.set(key, value);
  }

  set(key: string, value: string | null) {
    if (key in DEFAULTS) this.values[key] = value ?? DEFAULTS[key];
  }

  action(key: string): number {
    if (key === 'Enter') return CLICK;
    if (key === 'Escape') return BACK;
    return ACTIONS[this.values[`preset_${key}`]] ?? 0;
  }

  dial(deltaX: number): number {
    return Math.sign(deltaX) * (this.values.dial_reversed === 'true' ? -1 : 1);
  }
}
