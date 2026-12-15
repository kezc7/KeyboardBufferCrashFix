# Keyboard Buffer Crash Fix

An SKSE plugin for Skyrim AE 1.6.1170 and 1.7.104 that fixes a vanilla crash in the keyboard update.

## The crash

Every frame the game asks DirectInput for the keys pressed since the last frame. It sets the record count to 10 (the size of its buffer), asks for the records, and doesn't check whether DirectInput answered. When the read fails, the count stays 10 and the game reads ten records it wasn't given. A record that was never written holds leftover memory, and its "key code" is used as an index into a 256-byte key table, which reads far outside it.

In normal play the read doesn't fail. It does fail if the keyboard is updated while Windows is still activating the game window, which is what Alt-Tab Stuck Key Fix does when you click back into the game. The crash log shows an access violation at `SkyrimSE.exe+0xCDE0A2` (ID 68782), with `BSWin32KeyboardDevice` in a register, called from `AltTabFix.dll` through the window procedure.

## The fix

The game's read (ID 68678) is replaced by the same read, done the same way: Acquire, Poll, GetDeviceData. There are two differences:

- If there is no device, or the read fails, the count is set to 0. That update gets no keys, and the next frame reads them as usual.
- Records whose key code doesn't fit the key table are dropped. This has never been seen, but the check is cheap.

Nothing else in the game is changed. Alt-Tab Stuck Key Fix keeps working as before.

Before installing, the plugin checks that the code it replaces and its one caller are exactly the original code of the game version you run (1.6.1170 or 1.7.104). If they aren't, it doesn't install, says why in its log, and leaves the game unchanged.

## Log

`Documents\My Games\Skyrim Special Edition\SKSE\KeyboardBufferCrashFix.log`

- `installed at SkyrimSE+CDA6F0 (ID 68678)`: the fix is active.
- `the keyboard read failed ...; used no keys this update`: the fix stepped in. Without it, this is where the game would have read records it wasn't given.
- `not installed`: another mod changed the same code. The log lists the code it found. The game runs as it would without this plugin.

## Requirements

- Skyrim AE 1.6.1170 or 1.7.104
- SKSE
- Address Library for SKSE Plugins

## Building

CommonLibSSE-NG goes in `lib/commonlibsse-ng` (not tracked). Then, from PowerShell 7:

```powershell
tools\package.ps1
```

This builds the release DLL, runs `fetchtest` (the read against a fake keyboard, with no game needed) and writes `dist\KeyboardBufferCrashFix-<version>.zip`.

## Licence

GPL-3.0-or-later with the Modding Exception. See `LICENSE` and `EXCEPTIONS.md`.

The DLL is built with CommonLibSSE-NG 7.0.0 and, through it, spdlog, DirectXTK and DirectXMath (MIT). Their notices are in `THIRD_PARTY_NOTICES.txt`.
