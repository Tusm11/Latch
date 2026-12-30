/**
 * Latch bridge.
 * Prod: window.latch is injected by the WebView2 host (settings-host).
 * Dev:  in-memory mock so `npm run dev` works in a plain browser.
 */

import type {
  ActionKey,
  Calibration,
  CalibrationStep,
  LatchBridge,
} from './types';

declare global {
  interface Window { latch?: LatchBridge; }
}

const MOCK_ACTIONS = [
  { key: 'none',              name: '(empty)',       group: 'None'      },
  { key: 'media_play_pause',  name: 'Play / Pause',  group: 'Media'     },
  { key: 'media_next',        name: 'Next track',    group: 'Media'     },
  { key: 'media_prev',        name: 'Prev track',    group: 'Media'     },
  { key: 'media_stop',        name: 'Stop',          group: 'Media'     },
  { key: 'volume_up',         name: 'Volume +',      group: 'Audio'     },
  { key: 'volume_down',       name: 'Volume -',      group: 'Audio'     },
  { key: 'volume_mute',       name: 'Mute',          group: 'Audio'     },
  { key: 'brightness_up',     name: 'Brightness +',  group: 'Display'   },
  { key: 'brightness_down',   name: 'Brightness -',  group: 'Display'   },
  { key: 'task_view',         name: 'Task View',     group: 'Window'    },
  { key: 'show_desktop',      name: 'Show Desktop',  group: 'Window'    },
  { key: 'desktop_left',      name: 'Desktop Left',  group: 'Window'    },
  { key: 'desktop_right',     name: 'Desktop Right', group: 'Window'    },
  { key: 'copy',              name: 'Copy',          group: 'Clipboard' },
  { key: 'paste',             name: 'Paste',         group: 'Clipboard' },
  { key: 'cut',               name: 'Cut',           group: 'Clipboard' },
];

const DEFAULT_CELLS: ActionKey[] = [
  'media_prev',      'media_play_pause', 'media_next',
  'volume_down',     'volume_mute',      'volume_up',
  'brightness_down', 'task_view',        'brightness_up',
];

function makeMockBridge(): LatchBridge {
  let enabled = true;
  let cells = [...DEFAULT_CELLS];
  let calib: Calibration = {
    known: true, min_x: 61, max_x: 1255, min_y: 70, max_y: 754,
  };
  return {
    async isEnabled()     { return enabled; },
    async isCoreRunning() { return true; },  // mock: pretend the core is up
    async setEnabled(v)   { enabled = v; console.log('[mock] enabled =', v); },
    async getLayout()     { return { cells: [...cells], actions: MOCK_ACTIONS }; },
    async setLayout(next) {
      await new Promise((r) => setTimeout(r, 60));
      cells = [...next];
      console.log('[mock] setLayout', cells);
    },
    async getCalibration() { return { ...calib }; },
    async startCalibration(onProgress) {
      const corners: Array<CalibrationStep['corner']> = ['TL','TR','BL','BR'];
      for (let i = 0; i < corners.length; i++) {
        onProgress?.({ index: i, total: 4, corner: corners[i] });
        await new Promise((r) => setTimeout(r, 1500));
      }
      onProgress?.({ index: 4, total: 4, corner: 'done' });
      const j = () => Math.floor(Math.random() * 8) - 4;
      calib = {
        known: true,
        min_x: 60 + j(), max_x: 1255 + j(),
        min_y: 70 + j(), max_y: 754 + j(),
      };
      return { ...calib };
    },
  };
}

export function getBridge(): LatchBridge {
  if (typeof window !== 'undefined' && window.latch) {
    console.info('[latch] using native WebView2 host bridge');
    return window.latch;
  }
  console.info('[latch] no host detected -- using in-memory mock (browser dev)');
  return makeMockBridge();
}
