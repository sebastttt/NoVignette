# Changelog

All notable changes to `NoVignette` are documented in this file.

## [1.0.0] - 2026-12-08

### Added
- Initial release for GTA VI Xbox Series build `1.0.2.1` (`0x6AF783D4`).
- PostFX constant buffer hook at `RVA 0x00A9E920` (`0x4EE7C63F`) removing radial vignette and edge tint.
- `PackPostFXGradient` call-site hooks (`0x017BF1D4`, `0x017BF567`, `0x017BF971`, `0x017BFFED`) neutralizing screen border darkening in `PS_Composite` & `BilateralGrid`.
- Always-active behavior without a toggle hotkey.
