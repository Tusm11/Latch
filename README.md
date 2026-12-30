# Latch

This is a simple windows app I made for devs, professionals or even regular people who want to get more productivity from laptop by using the gestures and haptics of your laptop's trackpad/touchpad.

Hold Right Ctrl, tap your Precision Touchpad, fire a shortcut.

Latch turns the empty space on your laptop trackpad into 9 cells (top-left, top, top-right, left, center, right, bottom-left, bottom, bottom-right). While Right Ctrl is held the cursor freezes and tapping a cell fires whatever you bound to it -- Play/Pause, Volume +, Mute, Task View, Copy, or any custom keyboard shortcut like Ctrl+Shift+S. Release Right Ctrl and the trackpad is back to normal.

This is a free Windows-only tool. It is loosely inspired by ZincWolf Trackpad (which is macOS-only and paid). The settings UI is loosely inspired by MSI Afterburner.

## Install

Grab the latest `LatchSetup.exe` from the
[Releases](https://github.com/Tusm11/Latch/releases) page and run it.

Windows SmartScreen will probably warn you the first time since the exe isn't code-signed. Click "More info" then "Run anyway".

After install:
- Latch runs in your system tray (look under the `^` arrow if you
  don't see the icon).
- On first launch the settings window opens automatically so you can
  see what you got.
- Right-click the tray icon for Open Settings, Start on boot (off by
  default), and Quit.

## Requirements

- Windows 10 or 11
- A **Precision Touchpad** (Settings -> Bluetooth & devices -> Touchpad -- if the page says "Your PC has a precision touchpad", you're fine). 
  Non-Precision touchpads do not expose per-finger data via HID, so Latch cannot read them.
- Microsoft Edge WebView2 Runtime (comes pre-installed on Windows 10+, used by the settings window).

## Use

1. Hold Right Ctrl.
2. Tap one of the 9 cells on your trackpad.
3. The action for that cell fires.

Open the settings window from the tray to remap any cell. Each cell
can be set to a preset (media/volume/brightness/task view/etc) or to
a custom keyboard shortcut you capture by pressing the keys yourself.

If calibration feels off (edge cells not firing), click "Re-calibrate"
in the settings window and touch each corner of your trackpad.

## Build from source

Requires:
- Visual Studio 2022 Build Tools with the C++ workload (for `cl.exe`)
- Node.js 18 or newer (for the settings UI)
- [Inno Setup 6](https://jrsoftware.org/isdl.php) if you want to
  produce an installer

From the x64 Native Tools Command Prompt for VS 2022:

```
cd src            &  build.bat        # latch.exe (the tray app)
cd ..\settings-ui &  npm install      # one time
                     npm run build    # dist\
cd ..\settings-host &  build.bat      # latch-settings.exe
                                      # first run downloads webview.h
                                      # and the WebView2 SDK (~3 MB)
```

To build the installer:

```
cd ..\installer
"C:\Program Files (x86)\Inno Setup 6\iscc.exe" latch.iss
# or open latch.iss in Inno Setup and press F9
```

Produces `LatchSetup.exe` next to the .iss file.

## Layout

```
Latch\
  src\                core: raw HID input, modifier hooks, zones, calibration, actions, layout parser, tray icon
  settings-ui\        React + TypeScript settings panel (Vite)
  settings-host\      C++ WebView2 window hosting settings-ui\dist\
  installer\          Inno Setup script + docs
  map\                small Win32 preview of the trackpad grid
  spike_a_raw_touch\  early proof that per-finger HID data works
  spike_b_cursor_freeze\  early proof that LL hooks can freeze cursor
```

The core and the settings window don't talk to each other directly.
They share a few cfg files in the install folder:

- `latch_layout.cfg`      -- cell -> action mapping
- `latch_calibration.cfg` -- 4-corner bounds
- `latch_enabled.cfg`     -- "1" or "0"
- `latch_heartbeat.cfg`   -- touched every second by the core so the
                             UI can tell the core is running
- `latch_calib_state.cfg` -- live calibration step for the UI overlay
- `latch_calibrate.trigger` -- UI writes this to ask the core to
                               re-calibrate; core deletes it on
                               pickup

The core watches these files and reloads live.

## Known issues

- **Brightness won't work on all laptops.** The WMI brightness class isn't exposed by every display driver, especially on some
  hybrid-GPU setups. If BL / BR don't do anything for you, rebind them to custom shortcuts matching your laptop's Fn+brightness keys.
- **Not signed.** SmartScreen will warn on first install until the
  binary earns enough reputation.
- **Precision Touchpad only.** Legacy Synaptics / Elan touchpads
  without the Windows Precision driver are not supported.

## License

MIT.
