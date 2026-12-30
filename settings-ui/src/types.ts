/**
 * Shared types between the React UI and the C host.
 */

export type ActionKey = string;        // "volume_up", "keys:ctrl+s", "none", etc.

export interface ActionDef {
  key: ActionKey;
  name: string;
  group?: string;
}

export interface Layout {
  cells: ActionKey[];                  // length 9, order TL..BR
  actions: ActionDef[];                // presets available in dropdowns
}

export interface Calibration {
  known: boolean;
  min_x: number;
  max_x: number;
  min_y: number;
  max_y: number;
}

export interface CalibrationStep {
  index: number;
  total: number;
  corner: 'TL' | 'TR' | 'BL' | 'BR' | 'done';
}

export interface LatchBridge {
  isCoreRunning(): Promise<boolean>;
  isEnabled(): Promise<boolean>;
  setEnabled(enabled: boolean): Promise<void>;
  getLayout(): Promise<Layout>;
  setLayout(cells: ActionKey[]): Promise<void>;
  getCalibration(): Promise<Calibration>;
  startCalibration(onProgress?: (s: CalibrationStep) => void): Promise<Calibration>;
}

export const CELL_META = [
  { code: 'TL', label: 'Top-Left'     },
  { code: 'T',  label: 'Top'          },
  { code: 'TR', label: 'Top-Right'    },
  { code: 'L',  label: 'Left'         },
  { code: 'C',  label: 'Center'       },
  { code: 'R',  label: 'Right'        },
  { code: 'BL', label: 'Bottom-Left'  },
  { code: 'B',  label: 'Bottom'       },
  { code: 'BR', label: 'Bottom-Right' },
] as const;

/* Pseudo-option that opens the custom-shortcut capture dialog. */
export const CUSTOM_ACTION_KEY = '__custom__';
