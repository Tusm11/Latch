# Latch installer

Builds `LatchSetup.exe`, a single installer you can share.

## One-time setup

Install Inno Setup 6+ from <https://jrsoftware.org/isdl.php>. ~2 MB.
Pick "innosetup-X.X.X.exe", run it, next-next-done.

## Build

### Option A - IDE

Double-click `latch.iss`. Inno Setup Compiler opens. Hit the Run menu's
"Compile" (or press F9). Watch the bottom pane for errors. On success,
`LatchSetup.exe` appears next to `latch.iss`.

### Option B - command line

```
"C:\Program Files (x86)\Inno Setup 6\iscc.exe" latch.iss
```

## What the installer does

1. Copies `latch.exe`, `latch-settings.exe`, `latch_map.exe`, and the
   built React UI (`settings-ui\dist\`) to `C:\Program Files\Latch\`.
2. Adds a Start Menu shortcut "Latch Settings".
3. Optionally creates a Desktop shortcut (checkbox during install).
4. Optionally registers Latch to auto-start at login (checkbox during
   install). Auto-start is done through `wscript.exe run-latch.vbs`
   which launches `latch.exe` with no console window.
5. Kicks off `latch.exe` right after install so the user doesn't need
   to reboot.
6. Writes an "InstallPath" value to `HKLM\Software\Latch` so the VBS
   launcher knows where to find `latch.exe`.

## Uninstall

Standard Add/Remove Programs entry. The uninstaller kills any running
`latch.exe` / `latch-settings.exe` and removes:
- All installed files
- The Start Menu + Desktop shortcuts
- The Run registry entry
- User-generated cfg files in the install dir

## Pre-build checklist

Before compiling the installer, make sure the three pieces are built:

```
cd ..\src           &  build.bat
cd ..\settings-ui   &  npm run build
cd ..\settings-host &  build.bat
```

The .iss file references those exact output paths and will refuse to
compile if any are missing.
