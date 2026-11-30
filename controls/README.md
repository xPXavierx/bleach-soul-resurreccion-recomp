# Controls: keyboard and controller mapping

Two small programs that the installer builds on the player's PC together with the game. `construir.py` runs `controls/build.py` with the same LLVM-MinGW right after `BleachRecomp.exe`.

| File (in the game's `bin\`) | What it does |
|---|---|
| `xinput1_4.dll` | Input layer the game loads. Remaps buttons, adds keyboard bindings, and reads PlayStation controllers directly. |
| `Bleach Controls.exe` | Editor for the settings, with a live test of what the game receives. It opens from the launcher's **Controls** button or the *Bleach Controls* Start menu shortcut. |

The game's own files are not changed. If this tool fails to build, the game still installs and plays as before.

## Features

- **Keyboard:** bind every PS3 input (face buttons, shoulders, L3/R3, Start/Select, D-pad, both sticks) with up to two keys each, mouse buttons 4/5 included. A *Walk* key gives slow movement.
- **Controllers:**
  - Xbox-style (XInput) pads, plus **DualShock 4 and DualSense / DualSense Edge read directly over USB or Bluetooth**, with no DS4Windows or Steam Input needed.
  - Remap any PS3 button to any controller button, including the PS button and the touchpad click.
  - Separate deadzones for each stick, a trigger threshold, swap sticks, invert Y, D-pad↔stick options.
- **Rumble:** strength, a minimum rumble length, and a "boost" option. The game pulses its motors for only a few frames, which at 60/120 FPS is ~30 ms and too short to feel on modern pads.
- **Live test panel:** shows exactly what the game will see, plus a *Test vibration* button that plays a typical in-game hit.
- **Live reload:** changes saved while the game is running apply within a second.

## Where the settings are

`controls.ini` lives in the launcher's data folder, `%LOCALAPPDATA%\BleachSoulResurreccion\controls.ini`, because the game's folder under Program Files is read-only for players. A portable copy whose `bin\` is writable keeps `bin\controls.ini` instead. With no file at all, the defaults apply (`controls.ini.example`). The uninstaller removes the file together with the other settings when asked to.

## Default keyboard layout

| PS3 | Key | PS3 | Key |
|---|---|---|---|
| Cross / Circle | Z / X | L1 / R1 | Q / W |
| Square / Triangle | A / S | L2 / R2 | 1 / 2 |
| Start / Select | Enter / Tab | L3 / R3 | C / V |
| D-pad + left stick | Arrow keys | Right stick (camera) | I J K L |
| Walk | Left Shift | | |

## How it works

The recompiled game reads pads only through `XInputGetState` / `XInputSetState` in `XINPUT1_4.dll` (`ps3recomp/libs/input/cellPad.c`). It converts XInput to PS3 input with a fixed table (A=Cross, B=Circle, …) and a fixed 7849 stick deadzone.

Windows loads a DLL from the exe's folder first, so `bin\xinput1_4.dll` sits in front of the system one. It then:

- loads the real `System32\xinput1_4.dll` and forwards every export;
- builds the XInput state that the game's fixed table turns into the PS3 buttons the player configured. Stick values are pre-compensated for the game's own deadzone, so the deadzone set in the tool is the one the player gets;
- merges the keyboard into port 0, but only while the game window is focused. Port 0 is always reported connected, which replaces `cellPad.c`'s hard-coded keyboard fallback;
- finds Sony pads with SetupAPI/HID, parses their input reports and sends rumble output reports (`src/ps_hid.h`). Covered reports:
  - DS4: USB `0x05`, Bluetooth `0x11`
  - DualSense: USB `0x02`, Bluetooth `0x31` with CRC32
  - Bluetooth "simple" `0x01` reports from both pads;
- holds each rumble pulse for at least `RumbleMinLength` ms.

## Building on its own

```
python controls/build.py --toolchain <llvm-mingw>\bin --saida <game>\bin
```

It works with the Windows LLVM-MinGW (`clang.exe`) and its Linux/macOS cross builds (`x86_64-w64-mingw32-clang`). `.github/workflows/controls.yml` builds it on every change with the same LLVM-MinGW release the installer downloads.

| File | Contents |
|---|---|
| `src/common.h` | config struct, settings location, INI load/save, key names, the mapping (shared) |
| `src/ps_hid.h` | DualShock 4 / DualSense HID reading + rumble (shared) |
| `src/xinput_proxy.c` | the `xinput1_4.dll` input layer |
| `src/xinput1_4.def` | its exports (same names/ordinals as the system DLL) |
| `src/config.c` | `Bleach Controls.exe` (Win32 GUI) |
| `res/` | icon + manifest (common controls v6, DPI aware, asInvoker) |

## Troubleshooting

- **Something happens on its own** (the character keeps turning, buttons get pressed by themselves): check `configuracao.json`. The ps3recomp testing switches `PAD_STICK`, `PAD_SCRIPT`, `PAD_STICK_SCRIPT`, `PAD_FILE`, `PAD_SWEEP` and `PAD_AUTOPRESS` inject input. They must be `null`.
- **Controller not seen:**
  - Open *Bleach Controls* and check the *Live test* panel.
  - PlayStation pads need *Options → Read PlayStation controllers directly* turned on.
  - The original DualShock 3 is not supported, because Windows needs its own driver for it.
- **If you also use DS4Windows or Steam Input,** the pad can show up twice. Only the first one drives the game; to avoid it, turn off direct PlayStation reading.
- **Logging:** add `Debug=1` under `[General]` in `controls.ini` to write `xinput_debug.log` next to it. It records connections, rumble requests and what was sent to the controller. Saving from the editor removes the line again.

## License

MIT (`LICENSE`). The installer ships it as `licencas\controls-LICENSE.txt`.
