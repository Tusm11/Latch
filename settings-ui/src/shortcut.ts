/**
 * Custom-shortcut helpers.
 *
 * Wire format stored in config: "keys:ctrl+shift+s"
 *   - modifiers in canonical order: ctrl, alt, shift, win
 *   - final token is the non-modifier key, lowercase
 *   - no spaces, joined by '+'
 *
 * The UI represents a captured shortcut as an array of "slots", where
 * each slot is one key (modifier or main key). The user keeps adding
 * slots until they've typed the whole combo they want.
 */

export const SHORTCUT_PREFIX = 'keys:';

export type Slot = string;   // one key token, lowercase: 'ctrl', 'shift', 'a', 'f5', ...

export function isShortcut(key: string): boolean {
  return key.startsWith(SHORTCUT_PREFIX);
}

export function parseShortcut(key: string): Slot[] {
  if (!isShortcut(key)) return [];
  return key.slice(SHORTCUT_PREFIX.length).split('+').filter(Boolean);
}

export function formatShortcut(slots: Slot[]): string {
  return SHORTCUT_PREFIX + slots.join('+');
}

/* Pretty display for a shortcut or an empty slot. */
export function prettySlot(s: Slot): string {
  const map: Record<string, string> = {
    ctrl:  'Ctrl',
    alt:   'Alt',
    shift: 'Shift',
    win:   'Win',
    space: 'Space',
    tab:   'Tab',
    enter: 'Enter',
    esc:   'Esc',
    backspace: 'Backspace',
    delete:    'Del',
    up:    '↑', down:  '↓', left: '←', right: '→',
  };
  if (s in map) return map[s];
  if (s.length === 1) return s.toUpperCase();
  return s;
}

export function prettyShortcut(key: string): string {
  const slots = parseShortcut(key);
  if (slots.length === 0) return '(empty)';
  return slots.map(prettySlot).join(' + ');
}

/* Translate a keydown event into a slot token. Returns null to ignore. */
export function slotFromEvent(e: KeyboardEvent): Slot | null {
  const code = e.key;
  // Pure modifier key presses on their own count as slots too (so the
  // user can bind "Ctrl + Alt + S" step by step).
  if (code === 'Control') return 'ctrl';
  if (code === 'Alt')     return 'alt';
  if (code === 'Shift')   return 'shift';
  if (code === 'Meta' || code === 'OS') return 'win';
  if (code === ' ') return 'space';
  if (code === 'ArrowUp')    return 'up';
  if (code === 'ArrowDown')  return 'down';
  if (code === 'ArrowLeft')  return 'left';
  if (code === 'ArrowRight') return 'right';
  if (code === 'Escape')    return 'esc';
  if (code === 'Enter')     return 'enter';
  if (code === 'Tab')       return 'tab';
  if (code === 'Backspace') return 'backspace';
  if (code === 'Delete')    return 'delete';
  if (/^F\d{1,2}$/.test(code)) return code.toLowerCase();
  if (code.length === 1) return code.toLowerCase();
  return null;
}
