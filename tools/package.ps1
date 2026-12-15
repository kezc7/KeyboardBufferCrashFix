# Builds KeyboardBufferCrashFix in release, runs fetchtest, and packages it for Mod Organizer 2:
#   dist\KeyboardBufferCrashFix-<version>.zip   (SKSE\Plugins\KeyboardBufferCrashFix.dll, .pdb, readme, licence)
# Run from PowerShell 7:  tools\package.ps1
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
. (Join-Path $PSScriptRoot 'build-env.ps1')

$version = (Select-String -Path (Join-Path $root 'xmake.lua') -Pattern "^local release_version = '([^']+)'").Matches[0].Groups[1].Value
if (-not $version) { throw 'no release_version in xmake.lua' }
if (-not (Test-Path (Join-Path $root 'lib\commonlibsse-ng\xmake.lua'))) { throw 'lib\commonlibsse-ng is missing (see README: Building)' }

# Always the AE-only release build, whatever the tree was last configured for.
xmake f -y -p windows -a x64 -m release --vs=2022 --skyrim_se=n --skyrim_ae=y --skyrim_vr=n
if ($LASTEXITCODE -ne 0) { throw 'configure failed' }

$started = Get-Date
xmake build -y fetchtest
if ($LASTEXITCODE -ne 0) { throw 'fetchtest build failed' }
xmake run fetchtest
if ($LASTEXITCODE -ne 0) { throw 'fetchtest failed' }
xmake build -y KeyboardBufferCrashFix
if ($LASTEXITCODE -ne 0) { throw 'build failed' }

$out = Join-Path $root 'build\windows\x64\release'
$dll = Get-Item (Join-Path $out 'KeyboardBufferCrashFix.dll')
$pdb = Get-Item (Join-Path $out 'KeyboardBufferCrashFix.pdb')
# xmake may skip an up-to-date link; a DLL older than the sources means a stale build.
$newestSource = Get-ChildItem (Join-Path $root 'src'), (Join-Path $root 'xmake.lua') -Recurse -File |
    Sort-Object LastWriteTime -Descending | Select-Object -First 1
if ($dll.LastWriteTime -lt $newestSource.LastWriteTime) { throw "stale DLL: older than $($newestSource.Name)" }
if ($dll.VersionInfo.FileVersion -ne "$version.0") { throw "DLL file version $($dll.VersionInfo.FileVersion) doesn't match $version" }

$name = "KeyboardBufferCrashFix-$version"
$stage = Join-Path $root "dist\$name"
$plugins = Join-Path $stage 'SKSE\Plugins'
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
New-Item -ItemType Directory -Force $plugins | Out-Null
Copy-Item $dll.FullName, $pdb.FullName $plugins
Copy-Item (Join-Path $root 'README.md') (Join-Path $plugins 'KeyboardBufferCrashFix-readme.md')
Copy-Item (Join-Path $root 'LICENSE') (Join-Path $plugins 'KeyboardBufferCrashFix-LICENSE.txt')
Copy-Item (Join-Path $root 'EXCEPTIONS.md') (Join-Path $plugins 'KeyboardBufferCrashFix-EXCEPTIONS.md')

$zip = Join-Path $root "dist\$name.zip"
if (Test-Path $zip) { Remove-Item -Force $zip }
& "$env:SystemRoot\System32\tar.exe" -a -cf $zip -C $stage SKSE
if ($LASTEXITCODE -ne 0) { throw 'zip failed' }

$hash = (Get-FileHash -Algorithm SHA256 $dll.FullName).Hash
Write-Host "Packaged: $zip"
Write-Host "DLL $($dll.VersionInfo.FileVersion), SHA-256 $hash (built after $started)"
