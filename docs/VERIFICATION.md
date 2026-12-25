# 技术与验证记录 / Verification record

- Date: 2026-12-25 (Asia/Shanghai)
- Environment: Windows 11 x64; Steam Forza Horizon 4 1.478.564.0; 2014 Porsche 918 Spyder; offline single-player free roam.
- Final build: **v2.0.0**
- Result: automatic in-process loading, version/vtable validation, automatic write, independent read-back, and the in-game F9 toggle were verified.

## Artifact hashes

~~~text
dinput8.dll               C39D2AA9E23F77011E1E73ABA96942ADF16E717A71368430A2F4F513DEA804B2
FH4DrivatarControl.asi    F21F8B4F0EE57D222709FB88C772B290BFB8864C49B94869C67BE3CC60363F4F
FH4DrivatarControl.ini    6A8713463D13C5854475A072B312A1FB78D437F5040EFC6A611F5FADC39650BF
~~~

The complete file list with hashes is in [dist/SHA256SUMS.txt](../dist/SHA256SUMS.txt).

## 1. Isolated loader smoke test (no game required)

A small test executable named ForzaHorizon4.exe imported DirectInput8Create and was placed beside dinput8.dll. This verifies the same import-resolution path used by the game.

- DirectInput8Create returned S_OK (0x00000000) and produced a real Direct Input object.
- The loader log reported “system dinput8 forward: OK”.
- The loader enumerated .asi files under FH4Mods, recursively, and loaded FH4DrivatarControl.asi.
- The .asi logged its own version check and correctly refused to scan because the test executable is not game version 1.478.564.0.

The smoke-test source is in [loader_smoke.c](../tests/loader_smoke.c). The temporary test executable and build intermediates are not part of the repository.

## 2. In-game final-build check

1. Launched through Steam in the normal way (steam://rungameid/1293830).
2. At 19:51:32 the dinput8.dll loader ran inside PID 16692: forwarding OK; it loaded FH4DrivatarControl.asi from FH4Mods.
3. At 19:51:34 the .asi started: file version 1.478.564.0 matched; the image (vtable) signature passed.
4. While the game was still loading, two scans reached the 2-second budget after reading 48 MB and stopped, then retried after 10 seconds. This is the intended loading-time guard.
5. At 19:52:19 it found FreeroamDrivatarComponent at 0x1E57C9340B0:
   - MinDrivatarsForFreeroam = 11, MaxDrivatarsToAcquire = 15
   - 237,568 KB read in 94 ms
   - wrote 0 / 0 and read back “已应用 (自动)”.
6. The independent old read-only checker (FH4DrivatarControl.exe --check, not part of this repo) reported the same object and current fields Min=0, Max=0.
7. The free-roam screenshot [after-auto-applied.png](screenshots/after-auto-applied.png) was captured after applying; no named/leveled Drivatar was visible.
8. Exited the game with Alt+F4; no Forza or Steam process was left afterward.

## 3. F9 toggle (same ASI build, byte-identical hash)

- A fast tap (not holding the key) logged “热键 F9: 切换为 关闭” and restored Min=11, Max=15.
- The independent read-only check showed Min=11, Max=15.
- A second fast tap logged “热键 F9: 切换为 启用” and wrote 0 / 0 again; independent read-back showed 0 / 0.
- After toggling off, the fields were 11/15. In this v2 observation window, no newly spawned Drivatar was visually confirmed after about a minute and a short drive. An earlier v1 check on the same game build did see Drivatars reappear after restoring 11/15. Therefore we do not claim a fixed “reappears within X seconds” value for v2.

## 4. Static checks

- Artifact architecture: x86-64 DLLs.
- dinput8.dll exports only DirectInput8Create (it does not import dinput8.dll itself; it loads System32 by full path).
- The .asi is a 64-bit DLL and exports its compiler CRT symbols; this is expected for the Zig toolchain.
- Get-AuthenticodeSignature: both artifacts are NotSigned.
- Windows Defender: custom scan of dist returned no new threat detection. This is not a guarantee against false positives by other security tools.

## 5. Steam boundary

The mod itself reads/writes files only inside the game directory and the game process memory. It does not edit Steam configuration, launch options, registry, startup shortcuts, services, or scheduled tasks. No FH4DrivatarControl auto-start entry or watcher process remained after testing.

For the in-game validation, the game was launched and exited normally through Steam. Steam may update its own recent-play state files during a normal launch; that is Steam's own behavior, not a write made by the mod. No manual Steam configuration file edit was performed.

## 6. Not verified

- Events, Horizon Stories, online modes, long-duration stability.
- Quantitative comparison of ordinary NPC traffic; only the code path was reviewed (it does not touch CarSpawnModule), together with qualitative screenshots.
- Behavior after a game update.
