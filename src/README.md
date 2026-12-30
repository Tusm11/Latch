# Latch

Hold a modifier key, your Precision Touchpad becomes a control surface.
Release, it's a normal trackpad again.

**Status: Phase 1 skeleton.** Input + hooks combined. No HUD, no zones,
no actions, no settings UI yet. Hold Right Ctrl -> cursor freezes and
touch reports print to console. That's it so far.

## Build

From **x64 Native Tools Command Prompt for VS 2022**:

```
cd /d D:\Latch\src
build.bat
latch.exe
```

Hold Right Ctrl; move a finger across the trackpad; release.

## Files

- `main.c`      wires the modules, runs the message loop
- `input.h/c`   Raw Input + HID parsing (lifted from spike A)
- `hooks.h/c`   LL keyboard + mouse hooks, latch state (lifted from spike B)

## Roadmap

1. [x] Spike A - raw touch data to console
2. [x] Spike B - modifier + cursor freeze
3. [x] Phase 1 - combine into project skeleton
4. [ ] Phase 2 - zones (left-edge / right-edge / top-buttons / center)
5. [ ] Phase 3 - actions (brightness, volume, SendInput)
6. [ ] Phase 4 - HUD (Direct2D transparent overlay)
7. [ ] Phase 5 - drawn gestures ($P recognizer)
8. [ ] Phase 6 - TOML config + per-app layouts + templates
9. [ ] Phase 7 - system tray + settings window
10. [ ] Phase 8 - installer + code signing + website
