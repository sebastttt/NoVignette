# NoVignette

Removes the radial vignette, edge-darkening tint, and dark screen borders/gradients in **GTA VI (Xbox Series build `1.0.2.1`)**.

## Features

- Intercepts the PostFX constant buffer (`POSTFX_CB_HASH = 0x4EE7C63F`, size `0x570`) at `RVA 0x00A9E920` -> `0x00A9EB60` to zero radial vignette (`+0x22C`) and neutralize edge-darkening tint (`+0x260..+0x26C`).
- Neutralizes vertical and horizontal screen gradient stops (`+0x00`, `+0x10`, `+0x20`, `+0x44`, `+0x54`, `+0x64` -> `(1.0, 1.0, 1.0)`) across all 4 `PackPostFXGradient` call sites (`0x017BF1D4`, `0x017BF567`, `0x017BF971`, `0x017BFFED` -> `0x025F2A60`) used by `PS_Composite` and `BilateralGrid`.
- Always active as soon as loaded (no toggle hotkey).

## Requirements

- **Game:** GTA VI Xbox Series build `1.0.2.1` (`TimeDateStamp = 0x6AF783D4`, `SizeOfImage = 0x0B06D000`)
- **Loader:** [`larpcity/larp`](https://github.com/larpcity/larp) with `ViceHook.dll`
- **OS:** Windows 10 / 11 (x64)

## Installation

1. Download `NoVignette.asi` from Releases or build it from source.
2. Copy `NoVignette.asi` into `<GTA6_Launcher>\mods\`.
3. Launch the game through the launcher.

### Uninstall

Delete `NoVignette.asi` (and optionally `NoVignette.log`) from `<GTA6_Launcher>\mods\`.

## Building from Source

Requires LLVM/Clang for Windows x64 (for example MSYS2 UCRT64 `mingw-w64-ucrt-x86_64-clang`):

```powershell
# PowerShell build script (outputs dist\NoVignette.asi)
./build.ps1
```

Or with `make` / `clang` directly:

```bash
make
# or:
clang -shared -O2 -Wall -Wextra -Werror -o dist/NoVignette.asi src/NoVignette.c -lpsapi -luser32
```

## Troubleshooting

- Check `<GTA6_Launcher>\mods\NoVignette.log` after launching the game.
- Expected log entries:
  - `hooks installed: vignette & dark screen edges OFF (always active)`
  - `first PostFX CB neutralized (...)`
  - `first screen gradient neutralized (PostFX + BilateralGrid)`

## Compatibility

- **Multiplayer:** Singleplayer / offline only.
- **Conflicts:** Hooks `RVA 0x00A9E920` and `0x017BF1D4`/`0x017BF567`/`0x017BF971`/`0x017BFFED`. Compatible with `NoVehicleAutoCenter`, `CameraViewCycle`, `FlightControls`, and `CarControls`.

## Credits & AI Disclosure

- **Credits:** Uses the build `1.0.2.1` ASI loader (`ViceHook.dll`) from [`Darner / larpcity/larp`](https://github.com/larpcity/larp) (`GPL-3.0`).
- **AI Disclosure:** Developed with the assistance of Google Antigravity (AI coding assistant).

## License

Licensed under the [GNU General Public License v3.0](./LICENSE).
