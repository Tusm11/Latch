# Spike A - Raw Touch Input

Proves we can read per-finger X / Y / contact-id / tip-switch from the
Precision Touchpad on Windows via Raw Input + HID API.

This is **not** Latch. It's the input spike. Nothing else: no modifier
key, no cursor suppression, no HUD, no actions. Just the data stream.

## Build

Open **x64 Native Tools Command Prompt for VS 2022**, `cd` to this folder,
run:

```
build.bat
```

Produces `spike_a.exe`.

## Run

```
spike_a.exe
```

Touch the trackpad with one or more fingers. You should see lines like:

```
--- report (contacts=2) ---
  finger col=2   cid=0    x=14523  y=8841   tip=1
  finger col=3   cid=1    x=19002  y=6210   tip=1
```

`col` is the HID link-collection index. `cid` is the stable contact id
for that finger across reports. `x` / `y` are in the device's logical
coordinate space (not screen pixels). `tip=1` means the finger is
pressed down.

Ctrl+C to quit.

## What success looks like

- One finger: one `finger` line per report, `tip=1` while touching.
- Two fingers: two lines per report, both with `tip=1`.
- Lift a finger: that `cid` stops appearing (or appears with `tip=0`
  briefly).
- `contacts=N` matches the number of fingers you're using.

## What failure looks like

- `RegisterRawInputDevices failed` — your touchpad is not exposed as a
  Precision Touchpad, or another process has an exclusive grab. Latch
  cannot be built on this machine as designed.
- `[device cached] ... collections=0` and no finger lines — the
  touchpad registered but isn't reporting the standard PTP HID
  collections. Unusual; investigate the HID report descriptor.
- One finger shows but a second never appears — the driver may be
  collapsing multi-touch into mouse emulation. Check that no Synaptics
  utility is overriding the Microsoft PTP settings.

## Files

- `main.c` - the whole spike
- `build.bat` - MSVC one-liner
- `README.md` - this file
