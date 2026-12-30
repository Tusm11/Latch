# Latch Settings Host

Tiny C++ program that opens a native Win32 window hosting a WebView2
browser. Loads the React settings UI from `../settings-ui/dist/index.html`
and exposes `window.latch.*` functions that read/write Latch's config
files.

## Build

Open **x64 Native Tools Command Prompt for VS 2022**, cd here, run:

```
build.bat
```

First run downloads about 3 MB into `vendor/`:
- `webview.h` from the webview project (v0.10.0, single-file, MIT)
- Microsoft WebView2 SDK from nuget.org

Subsequent runs skip the downloads and go straight to compile.

Produces `latch-settings.exe`.

## Run

Make sure the React UI is built first:

```
cd ..\settings-ui
npm install
npm run build
```

Then:

```
cd ..\settings-host
latch-settings.exe
```

## How it talks to the core

The settings host doesn't talk to `latch.exe` directly. It reads and
writes config files in `..\src\`:

- `latch_layout.cfg`      - the 9-cell action mapping
- `latch_calibration.cfg` - the 4-corner calibration bounds
- `latch_enabled.cfg`     - "1" or "0"
- `latch_calibrate.trigger` - writing this file asks the core to start
                              a new calibration flow

The core (`latch.exe`) polls these files and reloads live, so changes
in the settings UI apply without restarting the core.
