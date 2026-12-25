# FH4 Drivatar Remover

**A clean, automatic free-roam Drivatar remover for Forza Horizon 4 (single-player).**

[中文](README.md) · [Technical verification](docs/VERIFICATION.md) · [Changelog](CHANGELOG.md)

> **This mod is for single-player Forza Horizon 4 only. It removes all Drivatar (player-like AI driver) vehicles from free roam and does not include NPC vehicles.**

![Free roam after the mod is applied](docs/screenshots/after-auto-applied.png)

## Features

- Removes existing Drivatar vehicles in single-player free roam.
- Prevents new Freeroam Drivatars from being acquired.
- **Does not touch NPC vehicles** (ordinary ambient traffic), the player's car, roads, buildings, vegetation, or weather.
- Does not modify events, Horizon Stories, or race opponents; it targets the free-roam Drivatar system.
- Does not modify saves, game files, car performance, physics, or the in-game economy.
- Loads automatically when the game starts; no separate launcher.
- Press <kbd>F9</kbd> in game to toggle it off/on for the current session.

### Drivatars vs. NPC vehicles

| Type | Affected | Description |
|---|---|---|
| Drivatar vehicles | Yes | AI drivers in free roam with player name / level nameplates, controlled by FreeroamDrivatarComponent |
| NPC vehicles | No | Ordinary ambient traffic; no player nameplate |
| Event / race opponents | No | Belong to event logic; not the free-roam Drivatar component |
| Player vehicle | No | Not modified |

## Requirements

- Forza Horizon 4 — **Steam**, version **1.478.564.0**
- Mode: single-player, offline free roam
- Windows 10 / 11 x64
- Other versions and Microsoft Store / Xbox builds are untested. The mod refuses to write if the file version or vtable signature does not match.

## Install

The **dist/** directory is the ready-to-use build:

- dist/dinput8.dll
- dist/FH4Mods/FH4DrivatarControl/FH4DrivatarControl.asi
- dist/FH4Mods/FH4DrivatarControl/FH4DrivatarControl.ini

1. Exit Forza Horizon 4.
2. Copy **dinput8.dll** and the **FH4Mods** folder from dist/ into the ForzaHorizon4 game folder (next to ForzaHorizon4.exe).
3. If the game folder already has another dinput8.dll loader, do **not** overwrite it; loader coexistence is not implemented.
4. Start the game normally through Steam and enter offline single-player free roam. No extra executable needs to be started.

The dinput8.dll loader is a one-time install. To update the mod later, replace only FH4Mods/FH4DrivatarControl/.

## Usage

- Enter offline single-player free roam and let the map finish loading.
- The mod periodically scans for the target component. Once found, it changes two fields from 11 / 15 to 0 / 0.
- Existing named Drivatars disappear shortly after; no new ones are acquired.
- <kbd>F9</kbd> toggles off (restores the original fields) and on (writes 0 / 0 again).
- On exit, all memory writes disappear with the game process.

### Confirm from the logs

- FH4Mods/FH4ModsLoader.log
- FH4Mods/FH4DrivatarControl/FH4DrivatarControl.log

Look for:

~~~text
已应用 (自动): MinDrivatarsForFreeroam=0, MaxDrivatarsToAcquire=0
~~~

A "time budget" abort while the game is still loading is expected: each scan pass is limited to 2 seconds and retried later.

## Configuration

Edit FH4Mods/FH4DrivatarControl/FH4DrivatarControl.ini and restart the game.

| Key | Default | Meaning |
|---|---|---|
| StartEnabled | 1 | Apply immediately after locating the component; 0 waits for F9 |
| ToggleHotkey | F9 | F1–F12 or a chord such as CTRL+ALT+D; empty disables the hotkey |
| RefreshMs | 250 | Recheck/repair interval after applying, 100–5000 ms |
| RequireVersion | 1 | Require game version 1.478.564.0 before writing |
| Verbose | 1 | Write diagnostic logs for unsuccessful scans |

## How it works

This is native in-process C code. It is loaded through dinput8.dll, which the game already imports:

1. **Loader**: Full-game launches resolve DirectInput8Create from the local dinput8.dll; the loader forwards calls to C:\Windows\System32\dinput8.dll and, from a worker thread, loads .asi files from FH4Mods.
2. **Version check**: Confirms ForzaHorizon4.exe is 1.478.564.0.
3. **Signature check**: Validates the primary and secondary FreeroamDrivatarComponent vtable pointers.
4. **Locate the object**: Scans readable private memory from largest regions first for the primary vtable pointer, then validates the candidate with the secondary vtable.
5. **Write**: Changes only two 32-bit integers:
   - MinDrivatarsForFreeroam (+0x108, normally 11)
   - MaxDrivatarsToAcquire (+0x158, normally 15)
   Setting both to 0 keeps the free-roam Drivatar pool empty.

It does not patch the .text section, saves, registry, Steam configuration, Steam launch options, services, or ambient-traffic CarSpawnModule.

## Uninstall

- Exit the game.
- Delete FH4Mods/FH4DrivatarControl/.
- If dinput8.dll exists only for this mod, delete it as well.
- To disable only the current session, press F9 in game.

## Version

- **v2.0.0** — 2026-12-25
- In-process auto loading, F9 toggle, large-region-first scanning, 2-second scan budget.
- Bilingual README and final verification records.
- File hashes: [dist/SHA256SUMS.txt](dist/SHA256SUMS.txt)

## Repository layout

~~~text
FH4-Drivatar-Remover/
├─ README.md / README.en.md
├─ CHANGELOG.md
├─ .gitignore
├─ build.ps1
├─ src/                       Native C source and config template
├─ dist/                      Ready-to-install binaries
├─ docs/                      Verification record and screenshot
└─ tests/                     Loader smoke-test source
~~~

No textures, models, or third-party runtimes are included — this is a native DLL mod.

## Build

Requires Zig 0.17.1:

~~~powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\build.ps1 -Zig "C:\path\to\zig.exe"
~~~

The script writes to dist/. See build.ps1 and docs/VERIFICATION.md for details.

## Verified / not verified

- Verified: Steam 1.478.564.0; automatic dinput8 loading; version and vtable checks; automatic 11/15 → 0/0; independent --check readback; fast F9 toggling 0/0 → 11/15 → 0/0.
- Not verified: events, Horizon Stories, online modes, long-duration stability, quantitative NPC traffic comparison.
- In the v2 observation window after toggling off, no new Drivatar was visually confirmed; an earlier v1 check on the same game build did see Drivatars reappear after restoring 11/15.
- Environment, log excerpts, and evidence boundaries: [docs/VERIFICATION.md](docs/VERIFICATION.md).

## Notes

- **Offline single-player only.** Modifying game memory may violate the game's terms of service.
- Steam game version 1.478.564.0 only; the mod refuses to write after an unsupported update.
- Unofficial mod. Forza Horizon 4 is a trademark of its respective owners.
- The DLLs are unsigned; security software may flag them. Keep your security protections enabled.
- Do not overwrite another mod's existing dinput8.dll loader.
- No LICENSE file is included; unless otherwise stated, the code is copyright its repository owner.
