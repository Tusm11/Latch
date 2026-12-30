# Latch Settings UI

React + TypeScript settings panel for Latch. Runs inside a native
WebView2 window launched by `latch-settings.exe` (not shipped yet), or
standalone in a browser for development.

## Dev

```
npm install
npm run dev
```

Opens on <http://localhost:5173>. In dev the UI uses an in-memory mock
bridge, so you can iterate without the C host running.

## Build

```
npm run build
```

Produces `dist/` - a single self-contained HTML + assets. The C host
loads `dist/index.html` directly.

## Structure

- `src/App.tsx`    main screen (9-cell grid + calibration panel)
- `src/latch.ts`   bridge to `window.latch.*` (mock in dev)
- `src/types.ts`   shared types with the C host
- `src/styles.css` dark theme
