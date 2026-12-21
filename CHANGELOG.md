# Changelog

## 1.2.3 - GOG 1.6.659 Experimental (2026-12-21)

- Experimental build: also runs on GOG Skyrim AE 1.6.659.

## 1.2.2 (2026-12-19)

- Supports the GOG release of Skyrim AE (1.6.1179).

## 1.2.1 (2026-12-16)

Documentation only. The DLL is 1.2.0's, byte for byte (its log still says 1.2.0.0).

- **Played on SE 1.5.97** (Steam, SKSE 2.0.20), in two runs:
  - a plain install: the log said `installed at SkyrimSE+C166D0 (ID 67376)`, Alt-Tab was used a lot, and the game didn't crash;
  - a Mod Organizer 2 list with Alt-Tab Stuck Key Fix (`AltTabFix.dll`), the mod whose refocus triggers the crash: the same log line, Alt-Tab used over and over, and no crash.
- Neither log has a `the keyboard read failed` or `the keyboard had no DirectInput device` line (only the version and install lines), so no keyboard read failed in either run: the crash case didn't come up, and the fix didn't have to step in. On 1.5.97 the fix installs; it hasn't yet been seen catching a failed read there.

## 1.2.0 (2026-12-16)

**Skyrim SE 1.5.97 support**, from the same DLL. AE 1.6.1170 and 1.7.104 behave as in 1.1.1.

- **The same crash exists on 1.5.97.** SE's keyboard read (ID 67376) is byte for byte AE's (ID 68678): when there is no device it returns with the count untouched, and it never checks whether `GetDeviceData` worked. Its only caller, `BSWin32KeyboardDevice::Process` (ID 67472), sets the count to 10 first and then uses each record's key code as an index into the 256-byte key table, with no check. This was read from `SkyrimSE.exe` 1.5.97.0 itself and the SE Address Library, not from a running game.
- **One DLL for SE 1.5.97, AE 1.6.1170 and AE 1.7.104.** Each build has its own row of IDs and code fingerprints. On SE the plugin replaces 67376 and checks 67472 up to its call. On AE nothing changed: same IDs, same fingerprints, same checks, same log lines.
- **Loads on exactly those three versions.** The SE loader's query and the AE loader's version data both list SE 1.5.97, AE 1.6.1170 and AE 1.7.104. Every install check stays, and on any mismatch nothing is patched.
- The version data's unused runtime slots are now zeros (1.1.1 wrote 1.0.0.0 there, which SKSE ignored).
- The log names the build when a check fails, for example `isn't the original SE 1.5.97 code`.
- `fetchtest` checks the fingerprint table: the three rows, SE's IDs and fingerprints, and AE's rows as in 1.1.1. No game code is in the tests.
- The CommonLib build now includes SE (`--skyrim_se=y --skyrim_ae=y`).
- The download includes this changelog (`KeyboardBufferCrashFix-CHANGELOG.md`).

Not yet played on 1.5.97 when released; see 1.2.1 for the first runs.

## 1.1.1 (2026-12-15)

Build and packaging only; the DLL's code is 1.1.0's.

- Release builds go through neutral paths, so the DLL and PDB hold no local paths.
- The download includes the third-party notices (CommonLibSSE-NG, spdlog, DirectXTK, DirectXMath).

## 1.1.0 (2026-12-15)

- AE 1.7.104 support. Its read is byte for byte 1.6.1170's; the caller has the same layout with a different hash.

## 1.0.0 (2026-12-15)

- First release, for AE 1.6.1170.
