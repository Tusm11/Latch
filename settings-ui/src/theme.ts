/**
 * Theme persistence + switching.
 *
 * In dev we persist to localStorage. In production (C host) the host
 * can override by injecting a preferred theme on load. User choice is
 * authoritative over system preference.
 */

export type Theme = 'dark' | 'light' | 'system';

const KEY = 'latch.theme';

export function getStoredTheme(): Theme {
  try {
    const v = localStorage.getItem(KEY);
    if (v === 'light' || v === 'dark' || v === 'system') return v;
  } catch {}
  return 'system';
}

export function storeTheme(t: Theme) {
  try { localStorage.setItem(KEY, t); } catch {}
}

function resolveTheme(t: Theme): 'dark' | 'light' {
  if (t === 'dark' || t === 'light') return t;
  if (typeof window !== 'undefined' && window.matchMedia) {
    return window.matchMedia('(prefers-color-scheme: light)').matches
      ? 'light' : 'dark';
  }
  return 'dark';
}

export function applyTheme(t: Theme) {
  const resolved = resolveTheme(t);
  document.documentElement.setAttribute('data-theme', resolved);
}
