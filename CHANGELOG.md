# Changelog

## v2.0.0 — 2026-12-25

### Added

- In-game auto loading through the game's existing dinput8.dll import, with a small loader that also forwards DirectInput8Create to the system DLL.
- Automatic suppression of the single-player free-roam Drivatar component.
- F9 toggle; restores the original component values when switched off.
- Large-region-first scanning, 2-second scan budget, and retry backoff.
- Bilingual documentation, verification record, and a normal-launch test.

### Verified

- Steam Forza Horizon 4 1.478.564.0, offline single-player free roam.
- Version/vtable validation, automatic 11/15 → 0/0 write, independent read-back, and quick F9 toggling.

## v1 (earlier local prototype, not part of this repository)

A manually started external C# controller proved the two field offsets. v2 supersedes it with in-process auto loading and no background executable.
