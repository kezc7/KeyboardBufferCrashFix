# Dot-source before any xmake command:  . tools\build-env.ps1
# xmake keeps its packages, cache and temporary files in this mod's own folder, never the user folder.
$kbcfRoot = Split-Path -Parent $PSScriptRoot
$kbcfXmake = Join-Path ([IO.Path]::GetPathRoot($kbcfRoot)) 'xmake-global\KeyboardBufferCrashFix'
$kbcfTemp = Join-Path $kbcfXmake 'tmp'
$env:XMAKE_GLOBALDIR = $kbcfXmake
$env:XMAKE_PKG_INSTALLDIR = Join-Path $kbcfXmake 'packages'
$env:XMAKE_PKG_CACHEDIR = Join-Path $kbcfXmake 'cache'
$env:XMAKE_TMPDIR = $kbcfTemp
$env:TMP = $kbcfTemp
$env:TEMP = $kbcfTemp
New-Item -ItemType Directory -Force -Path $kbcfXmake, $env:XMAKE_PKG_INSTALLDIR, $env:XMAKE_PKG_CACHEDIR, $kbcfTemp | Out-Null
# with this set, tools started by the build can't find programs beside themselves
Remove-Item Env:NoDefaultCurrentDirectoryInExePath -ErrorAction SilentlyContinue
