import { useCallback, useEffect, useRef, useState } from 'react';
import type {
  ActionDef, ActionKey, Calibration, CalibrationStep, Layout,
} from './types';
import { CELL_META, CUSTOM_ACTION_KEY } from './types';
import { getBridge } from './latch';
import { applyTheme, getStoredTheme, storeTheme, type Theme } from './theme';
import {
  formatShortcut, isShortcut, parseShortcut,
  prettyShortcut, prettySlot, slotFromEvent, type Slot,
} from './shortcut';

type Status = 'idle' | 'saving' | 'saved' | 'error';

export function App() {
  const bridge = useRef(getBridge());
  const [enabled, setEnabled] = useState<boolean>(true);
  const [coreRunning, setCoreRunning] = useState<boolean>(false);
  const [layout, setLayout] = useState<Layout | null>(null);
  const [calib, setCalib] = useState<Calibration | null>(null);
  const [status, setStatus] = useState<Status>('idle');
  const [statusMsg, setStatusMsg] = useState('');
  const [calibStep, setCalibStep] = useState<CalibrationStep | null>(null);
  const [customOpen, setCustomOpen] = useState<number | null>(null);

  const saveTimer = useRef<ReturnType<typeof setTimeout> | null>(null);

  const [theme, setTheme] = useState<Theme>(() => getStoredTheme());
  useEffect(() => { applyTheme(theme); storeTheme(theme); }, [theme]);

  useEffect(() => {
    (async () => {
      const [en, l, c, cr] = await Promise.all([
        bridge.current.isEnabled(),
        bridge.current.getLayout(),
        bridge.current.getCalibration(),
        bridge.current.isCoreRunning(),
      ]);
      setEnabled(en);
      setLayout(l);
      setCalib(c);
      setCoreRunning(cr);
    })();
  }, []);

  useEffect(() => {
    const id = setInterval(async () => {
      try { setCoreRunning(await bridge.current.isCoreRunning()); } catch {}
    }, 2000);
    return () => clearInterval(id);
  }, []);

  const flashStatus = useCallback((s: Status, msg: string) => {
    setStatus(s);
    setStatusMsg(msg);
    if (s === 'saved') {
      setTimeout(() => setStatus((cur) => (cur === 'saved' ? 'idle' : cur)), 1600);
    }
  }, []);

  const toggleEnabled = useCallback(async () => {
    const next = !enabled;
    setEnabled(next);
    try {
      await bridge.current.setEnabled(next);
      flashStatus('saved', next ? 'Latch enabled' : 'Latch disabled');
    } catch (e) {
      flashStatus('error', `Could not toggle: ${(e as Error).message}`);
      setEnabled(!next);
    }
  }, [enabled, flashStatus]);

  const persistLayout = useCallback(
    (nextCells: ActionKey[]) => {
      if (!layout) return;
      setLayout({ ...layout, cells: nextCells });
      flashStatus('saving', 'Saving');
      if (saveTimer.current) clearTimeout(saveTimer.current);
      saveTimer.current = setTimeout(async () => {
        try {
          await bridge.current.setLayout(nextCells);
          flashStatus('saved', 'Saved');
        } catch (e) {
          flashStatus('error', `Save failed: ${(e as Error).message}`);
        }
      }, 120);
    },
    [layout, flashStatus]
  );

  const updateCell = useCallback(
    (idx: number, nextKey: ActionKey) => {
      if (!layout) return;
      if (nextKey === CUSTOM_ACTION_KEY) {
        setCustomOpen(idx);
        return;
      }
      const next = [...layout.cells];
      next[idx] = nextKey;
      persistLayout(next);
    },
    [layout, persistLayout]
  );

  const saveCustomShortcut = useCallback(
    (idx: number, slots: Slot[]) => {
      if (!layout) return;
      const next = [...layout.cells];
      next[idx] = formatShortcut(slots);
      persistLayout(next);
      setCustomOpen(null);
    },
    [layout, persistLayout]
  );

  const runCalibration = useCallback(async () => {
    setCalibStep({ index: 0, total: 4, corner: 'TL' });
    try {
      const c = await bridge.current.startCalibration((s) => setCalibStep(s));
      setCalib(c);
      flashStatus('saved', 'Calibration updated');
    } catch (e) {
      flashStatus('error', `Calibration failed: ${(e as Error).message}`);
    } finally {
      setTimeout(() => setCalibStep(null), 500);
    }
  }, [flashStatus]);

  return (
    <div className="wrap">
      <TopBar enabled={enabled} onToggle={toggleEnabled} theme={theme} onThemeChange={setTheme} coreRunning={coreRunning} />

      <div className="hero">
        <h1>Latch</h1>
        <p className="tagline">
          Hold Right Ctrl and tap your trackpad to fire shortcuts without
          leaving the home row.
        </p>
      </div>

      <section className="section">
        <h2 className="section-title">Latch Settings</h2>

        <CalibrationRow
          calib={calib}
          onRecalibrate={runCalibration}
          busy={calibStep !== null}
        />

        {layout ? (
          <BindingsPanel
            cells={layout.cells}
            actions={layout.actions}
            onChange={updateCell}
            calib={calib}
          />
        ) : (
          <div className="empty">Loading&hellip;</div>
        )}
      </section>

      <div className={`status status-${status}`}>
        <span className="dot" />
        <span>{statusMsg || '\u00A0'}</span>
      </div>

      {calibStep && <CalibrationOverlay step={calibStep} />}

      {customOpen !== null && layout && (
        <CustomShortcutDialog
          cellIdx={customOpen}
          initial={isShortcut(layout.cells[customOpen])
            ? parseShortcut(layout.cells[customOpen]) : []}
          onCancel={() => setCustomOpen(null)}
          onSave={(slots) => saveCustomShortcut(customOpen, slots)}
        />
      )}
    </div>
  );
}

/* ---------- top bar: enable/disable toggle ---------- */

function TopBar({
  enabled, onToggle, theme, onThemeChange, coreRunning,
}: {
  enabled: boolean; onToggle: () => void;
  theme: Theme; onThemeChange: (t: Theme) => void;
  coreRunning: boolean;
}) {
  return (
    <div className="topbar">
      <div className="spacer">
        <span className={`core-badge ${coreRunning ? 'on' : 'off'}`}
              title={coreRunning ? 'latch.exe is running' : 'latch.exe is not running'}>
          <span className="core-dot" />
          Core {coreRunning ? 'running' : 'stopped'}
        </span>
      </div>
      <label className="theme-select">
        <span className="tog-label">Theme</span>
        <select
          value={theme}
          onChange={(e) => onThemeChange(e.target.value as Theme)}
          aria-label="Theme"
        >
          <option value="dark">Dark</option>
          <option value="light">Light</option>
          <option value="system">System</option>
        </select>
      </label>
      <label className="toggle" title={coreRunning ? '' : 'Core is not running; toggle has no effect'}>
        <span className={`tog-label ${enabled && coreRunning ? 'on' : 'off'}`}>
          {!coreRunning ? 'Core off' : enabled ? 'Enabled' : 'Disabled'}
        </span>
        <button
          type="button"
          role="switch"
          aria-checked={enabled}
          className={`switch ${enabled && coreRunning ? 'on' : 'off'}`}
          onClick={onToggle}
          disabled={!coreRunning}
        >
          <span className="knob" />
        </button>
      </label>
    </div>
  );
}

/* ---------- calibration row ---------- */

function CalibrationRow({
  calib, onRecalibrate, busy,
}: { calib: Calibration | null; onRecalibrate: () => void; busy: boolean }) {
  const known = calib && calib.known;
  return (
    <div className="calib-row">
      <div className="calib-left">
        <span className="calib-label">Trackpad</span>
        {known ? (
          <span className="badge good">Calibrated</span>
        ) : (
          <span className="badge warn">Not calibrated</span>
        )}
      </div>
      <button className="primary small" onClick={onRecalibrate} disabled={busy}>
        {known ? 'Re-calibrate' : 'Calibrate now'}
      </button>
    </div>
  );
}

/* ---------- bindings panel (preview + dropdowns) ---------- */

interface BindingsPanelProps {
  cells: ActionKey[];
  actions: ActionDef[];
  onChange: (idx: number, next: ActionKey) => void;
  calib: Calibration | null;
}

function BindingsPanel({ cells, actions, onChange, calib }: BindingsPanelProps) {
  // group actions for optgroups
  const groups: Record<string, ActionDef[]> = {};
  const order: string[] = [];
  for (const a of actions) {
    const g = a.group ?? 'Other';
    if (!(g in groups)) { groups[g] = []; order.push(g); }
    groups[g].push(a);
  }

  const displayFor = (k: ActionKey): string => {
    if (isShortcut(k)) return `Custom: ${prettyShortcut(k)}`;
    const a = actions.find((x) => x.key === k);
    return a?.name ?? k;
  };

  return (
    <div className="bindings">
      <SmallTrackpad highlights={cells} calib={calib} />
      <div className="dropdown-list">
        {CELL_META.map((cell, i) => {
          const current = cells[i];
          const custom = isShortcut(current);
          return (
            <div className="row" key={cell.code}>
              <span className="row-code">{cell.code}</span>
              <span className="row-label">{cell.label}</span>
              <select
                className={custom ? 'has-custom' : ''}
                value={custom ? CUSTOM_ACTION_KEY : current}
                onChange={(e) => onChange(i, e.target.value)}
                title={custom ? displayFor(current) : undefined}
              >
                {order.map((g) => (
                  <optgroup label={g} key={g}>
                    {groups[g].map((a) => (
                      <option key={a.key} value={a.key}>{a.name}</option>
                    ))}
                  </optgroup>
                ))}
                <optgroup label="Custom">
                  {custom && (
                    <option value={CUSTOM_ACTION_KEY}>
                      {prettyShortcut(current)}
                    </option>
                  )}
                  {!custom && (
                    <option value={CUSTOM_ACTION_KEY}>Custom shortcut...</option>
                  )}
                </optgroup>
              </select>
            </div>
          );
        })}
      </div>
    </div>
  );
}

/* ---------- small trackpad preview (left side of bindings) ---------- */

function SmallTrackpad({ highlights: _, calib }: { highlights: ActionKey[]; calib: Calibration | null }) {
  const w = 220;
  const aspect = calib && calib.known && (calib.max_y - calib.min_y) > 0
    ? (calib.max_x - calib.min_x) / (calib.max_y - calib.min_y)
    : 1.7;
  const h = Math.round(w / aspect);
  const cw = w / 3;
  const ch = h / 3;
  return (
    <svg
      className="small-pad"
      viewBox={`0 0 ${w} ${h}`}
      width={w}
      height={h}
      aria-hidden="true"
    >
      <rect x="1.5" y="1.5" width={w - 3} height={h - 3} rx="10" ry="10"
            fill="var(--bg-2)" stroke="var(--border-strong)" strokeWidth="1.2" />
      {[1,2].map((i) => (
        <line key={`v${i}`}
          x1={i*cw} y1={8} x2={i*cw} y2={h-8}
          stroke="var(--border)" strokeWidth="1" strokeDasharray="2 3" />
      ))}
      {[1,2].map((i) => (
        <line key={`h${i}`}
          x1={8} y1={i*ch} x2={w-8} y2={i*ch}
          stroke="var(--border)" strokeWidth="1" strokeDasharray="2 3" />
      ))}
      {CELL_META.map((c, i) => {
        const col = i % 3, row = Math.floor(i / 3);
        return (
          <text key={c.code}
            x={col*cw + cw/2} y={row*ch + ch/2 + 4}
            textAnchor="middle" fontSize="11" fontWeight="700"
            fontFamily="ui-monospace, Consolas, monospace"
            fill="var(--accent)">{c.code}</text>
        );
      })}
    </svg>
  );
}

/* ---------- custom shortcut dialog ---------- */

interface CustomDialogProps {
  cellIdx: number;
  initial: Slot[];
  onCancel: () => void;
  onSave: (slots: Slot[]) => void;
}

function CustomShortcutDialog({ cellIdx, initial, onCancel, onSave }: CustomDialogProps) {
  const [slots, setSlots] = useState<Slot[]>(() => {
    if (initial.length > 0) return initial;
    return ['', ''];  // default 2 empty slots
  });
  const [capturing, setCapturing] = useState<number | null>(() =>
    initial.length > 0 ? null : 0
  );

  useEffect(() => {
    if (capturing === null) return;
    const handler = (e: KeyboardEvent) => {
      if (e.key === 'Escape') { setCapturing(null); e.preventDefault(); return; }
      const s = slotFromEvent(e);
      if (!s) return;
      e.preventDefault();
      e.stopPropagation();
      setSlots((cur) => {
        const next = [...cur];
        next[capturing] = s;
        return next;
      });
      setCapturing((cur) => {
        if (cur === null) return null;
        // advance to next empty slot if any, else stop capturing
        const nextIdx = slots.findIndex((v, i) => i > cur && !v);
        return nextIdx >= 0 ? nextIdx : null;
      });
    };
    window.addEventListener('keydown', handler, true);
    return () => window.removeEventListener('keydown', handler, true);
  }, [capturing, slots]);

  const addSlot = () => {
    setSlots((cur) => [...cur, '']);
    setCapturing(slots.length);
  };

  const removeSlot = (i: number) => {
    setSlots((cur) => cur.filter((_, x) => x !== i));
    if (capturing === i) setCapturing(null);
  };

  const beginCapture = (i: number) => setCapturing(i);

  const canSave = slots.some((s) => s !== '');
  const cellCode = CELL_META[cellIdx].code;

  return (
    <div className="overlay-root" onClick={onCancel}>
      <div
        className="overlay-card wide"
        onClick={(e) => e.stopPropagation()}
      >
        <div className="dialog-head">
          <span className="code big">{cellCode}</span>
          <h2>Custom shortcut</h2>
        </div>
        <p className="muted small" style={{ margin: '4px 0 18px' }}>
          Click an empty slot and press a key. Add more slots for longer combos.
        </p>

        <div className="slot-row">
          {slots.map((s, i) => (
            <KeyChip
              key={i}
              slot={s}
              capturing={capturing === i}
              onClick={() => beginCapture(i)}
              onRemove={slots.length > 1 ? () => removeSlot(i) : undefined}
            />
          ))}
          <button type="button" className="ghost" onClick={addSlot}>
            + Add key
          </button>
        </div>

        <div className="preview-line">
          Preview:{' '}
          <strong>
            {slots.filter((s) => s !== '').map(prettySlot).join(' + ') || '(empty)'}
          </strong>
        </div>

        <div className="dialog-actions">
          <button type="button" className="ghost" onClick={onCancel}>Cancel</button>
          <button
            type="button"
            className="primary"
            disabled={!canSave}
            onClick={() => onSave(slots.filter((s) => s !== ''))}
          >
            Save
          </button>
        </div>
      </div>
    </div>
  );
}

function KeyChip({ slot, capturing, onClick, onRemove }: {
  slot: Slot; capturing: boolean; onClick: () => void; onRemove?: () => void;
}) {
  const empty = slot === '';
  return (
    <div className={`chip ${capturing ? 'capturing' : ''} ${empty ? 'empty' : ''}`}>
      <button type="button" className="chip-btn" onClick={onClick}>
        {empty ? (capturing ? 'Press a key' : 'Click & press') : prettySlot(slot)}
      </button>
      {onRemove && (
        <button type="button" className="chip-x" onClick={onRemove} aria-label="Remove">
          ×
        </button>
      )}
    </div>
  );
}

/* ---------- calibration overlay ---------- */

function CalibrationOverlay({ step }: { step: CalibrationStep }) {
  const corner = step.corner as string;
  const done     = corner === 'done';
  const starting = corner === 'starting' || corner === 'idle' || !['TL','TR','BL','BR','done'].includes(corner);

  const prompts: Record<string, string> = {
    TL: 'Touch the TOP-LEFT corner of your trackpad',
    TR: 'Touch the TOP-RIGHT corner',
    BL: 'Touch the BOTTOM-LEFT corner',
    BR: 'Touch the BOTTOM-RIGHT corner',
    done: 'All four corners captured',
  };

  return (
    <div className="overlay-root">
      <div className="overlay-card">
        {done ? (
          <>
            <div className="check-circle">
              <svg viewBox="0 0 24 24" width="36" height="36" fill="none"
                   stroke="currentColor" strokeWidth="3"
                   strokeLinecap="round" strokeLinejoin="round">
                <polyline points="5 13 10 18 19 7" />
              </svg>
            </div>
            <h2 style={{ margin: '14px 0 4px' }}>Done</h2>
            <p className="muted" style={{ marginTop: 0 }}>{prompts.done}</p>
          </>
        ) : starting ? (
          <>
            <div style={{ fontSize: 28, color: 'var(--accent)', margin: '8px 0 16px' }}>•••</div>
            <h2 style={{ margin: '14px 0 6px' }}>Preparing calibration</h2>
            <p className="muted" style={{ marginTop: 0 }}>
              Waiting for the Latch core to begin...
            </p>
          </>
        ) : (
          <>
            <CornerDiagram corner={corner as 'TL'|'TR'|'BL'|'BR'} />
            <h2 style={{ margin: '18px 0 6px' }}>{prompts[corner]}</h2>
            <p className="muted" style={{ marginTop: 0 }}>Then lift your finger.</p>
            <div className="progress">
              <div className="progress-bar"
                   style={{ width: `${(step.index / step.total) * 100}%` }} />
            </div>
            <p className="muted small">Step {step.index + 1} of {step.total}</p>
          </>
        )}
      </div>
    </div>
  );
}

function CornerDiagram({ corner }: { corner: 'TL'|'TR'|'BL'|'BR' }) {
  const w = 180, h = 110, r = 10;
  const pos = ({
    TL: { cx: 18, cy: 18 },
    TR: { cx: w - 18, cy: 18 },
    BL: { cx: 18, cy: h - 18 },
    BR: { cx: w - 18, cy: h - 18 },
  } as const)[corner];
  return (
    <svg viewBox={`0 0 ${w} ${h}`} width={w} height={h} aria-hidden="true">
      <rect x="2" y="2" width={w - 4} height={h - 4} rx="10" ry="10"
            fill="var(--bg-2)" stroke="var(--border-strong)" strokeWidth="1.5" />
      <circle cx={pos.cx} cy={pos.cy} r={r + 8} fill="var(--accent-bg)" className="pulse" />
      <circle cx={pos.cx} cy={pos.cy} r={r} fill="var(--accent)" />
    </svg>
  );
}
