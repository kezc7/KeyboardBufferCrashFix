# Keyboard Buffer Crash Fix 1.2.3 - GOG 1.6.659 Experimental

An SKSE plugin for Skyrim SE 1.5.97, AE 1.6.1170, AE 1.6.1179 (GOG) and AE 1.7.104 that fixes a vanilla crash in the keyboard update. This build also runs on GOG AE 1.6.659. One DLL covers all five.

## This build: GOG 1.6.659, experimental

I made this build for a GOG install downgraded to 1.6.659, for testing. It isn't the released mod: on every other version it does exactly what 1.2.2 does, and if you aren't on GOG 1.6.659 you should use 1.2.2.

- Built for GOG Skyrim 1.6.659 (SkyrimSE.exe file version 1.6.659.0) with SKSE 2.2.3 for GOG and Address Library for SKSE Plugins (the All in One / AE file, which has `versionlib-1-6-659-0.bin`).
- I checked the code it replaces against the 1.6.659 SkyrimSE.exe on disk: it is the same code as on 1.6.1170 and 1.6.1179, only placed differently. I haven't run it in a game yet.
- Install it like any SKSE plugin (a mod manager, or copy `SKSE\Plugins` into `Data`). Remove any other copy of `KeyboardBufferCrashFix.dll` first.
- What I need back: `skse64.log` and `KeyboardBufferCrashFix.log`, both in `Documents\My Games\Skyrim Special Edition GOG\SKSE\`, after one session in which you Alt-Tab out and back a few times.

## The crash

Every frame the game asks DirectInput for the keys pressed since the last frame. It sets the record count to 10 (the size of its buffer), asks for the records, and doesn't check whether DirectInput answered. When the read fails, the count stays 10 and the game reads ten records it wasn't given. A record that was never written holds leftover memory, and its "key code" is used as an index into a 256-byte key table, which reads far outside it.

In normal play the read doesn't fail. It does fail if the keyboard is updated while Windows is still activating the game window, which is what Alt-Tab Stuck Key Fix does when you click back into the game. The crash log shows an access violation at `SkyrimSE.exe+0xCDE0A2` (ID 68782), with `BSWin32KeyboardDevice` in a register, called from `AltTabFix.dll` through the window procedure.

SE 1.5.97 has the same code: its read (ID 67376) is byte for byte AE's, and its caller (ID 67472) uses the count the same way, with no check.

## The fix

The game's read (ID 68678 on AE, 67376 on SE) is replaced by the same read, done the same way: Acquire, Poll, GetDeviceData. There are two differences:

- If there is no device, or the read fails, the count is set to 0. That update gets no keys, and the next frame reads them as usual.
- Records whose key code doesn't fit the key table are dropped. This has never been seen, but the check is cheap.

Nothing else in the game is changed. Alt-Tab Stuck Key Fix keeps working as before.

Before installing, the plugin checks that the code it replaces, and its one caller up to the call, are exactly the original code of the game version you run (1.5.97, 1.6.659, 1.6.1170, 1.6.1179 or 1.7.104). If they aren't, it doesn't install, says why in its log, and leaves the game unchanged.

## Log

`Documents\My Games\Skyrim Special Edition\SKSE\KeyboardBufferCrashFix.log`

- `installed at SkyrimSE+CDA6F0 (ID 68678)` on AE 1.6.1170, `installed at SkyrimSE+CDC1A0 (ID 68678)` on GOG AE 1.6.1179, `installed at SkyrimSE+C4EC70 (ID 68678)` on GOG AE 1.6.659, `installed at SkyrimSE+C166D0 (ID 67376)` on SE 1.5.97: the fix is active. On GOG the line before it says `on Skyrim 1.6.1179.1` (or `1.6.659.1`): SKSE marks the GOG build with a final 1. That line also names this build, `(GOG 1.6.659 Experimental)`.
- `the keyboard read failed ...; used no keys this update`: the fix stepped in. Without it, this is where the game would have read records it wasn't given.
- `not installed`: another mod changed the same code. The log lists the code it found. The game runs as it would without this plugin.

## Requirements

- Skyrim SE 1.5.97, AE 1.6.1170, AE 1.6.1179 (GOG), AE 1.6.659 (GOG, this experimental build) or AE 1.7.104
- SKSE (on GOG 1.6.659: SKSE 2.2.3 for GOG)
- Address Library for SKSE Plugins

## Building

CommonLibSSE-NG goes in `lib/commonlibsse-ng` (not tracked). Then, from PowerShell 7:

```powershell
tools\package.ps1
```

This builds the release DLL for SE and AE, runs `fetchtest` (the read against a fake keyboard and the fingerprint table, with no game needed) and writes `dist\KeyboardBufferCrashFix-<version>.zip`.

## Changes

See `CHANGELOG.md` (`KeyboardBufferCrashFix-CHANGELOG.md` in the download). 1.2.3 (this experimental build) adds GOG AE 1.6.659, 1.2.2 added GOG AE 1.6.1179, and 1.2.0 added SE 1.5.97. On 1.5.97 it installs, and the game didn't crash with Alt-Tab Stuck Key Fix and heavy Alt-Tab use (two runs, 16 Dec 2026). No keyboard read failed in those runs, so the fix didn't have to step in.

## Licence

GPL-3.0-or-later with the Modding Exception. See `LICENSE` and `EXCEPTIONS.md`.

The DLL is built with CommonLibSSE-NG 7.0.0 and, through it, spdlog, DirectXTK and DirectXMath (MIT). Their notices are in `THIRD_PARTY_NOTICES.txt`.
