# Builds KeyboardBufferCrashFix in release through neutral paths (tools\neutral-paths.ps1), runs fetchtest,
# packages it for Mod Organizer 2 and checks that the DLL and PDB hold no local paths (pdbpaths.py):
#   dist\KeyboardBufferCrashFix-<version>.zip   (SKSE\Plugins\KeyboardBufferCrashFix.dll, .pdb, readme, changelog, licence, third-party notices)
# Run from PowerShell 7:  tools\package.ps1
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
. (Join-Path $PSScriptRoot 'build-env.ps1')

$version = (Select-String -Path (Join-Path $root 'xmake.lua') -Pattern "^local release_version = '([^']+)'").Matches[0].Groups[1].Value
if (-not $version) { throw 'no release_version in xmake.lua' }
if (-not (Test-Path (Join-Path $root 'lib\commonlibsse-ng\xmake.lua'))) { throw 'lib\commonlibsse-ng is missing (see README: Building)' }

# A release always starts from an empty build\ and .xmake\: MSVC merges type records from earlier builds, with their
# local paths, into the shared compile PDB, and /pathmap only rewrites the paths it sees in this run.
foreach ($dir in @((Join-Path $root 'build'), (Join-Path $root '.xmake'))) {
    if (Test-Path -LiteralPath $dir) { Remove-Item -LiteralPath $dir -Recurse -Force }
}
$lockPath = Join-Path $root 'xmake-requires.lock'
$lockBefore = [IO.File]::ReadAllText($lockPath).Replace("`r`n", "`n")

. (Join-Path $PSScriptRoot 'neutral-paths.ps1')
$neutral = Enter-NeutralPaths $root $env:XMAKE_GLOBALDIR
$started = Get-Date
try {
    Push-Location -LiteralPath $neutral.Root
    # Always the SE and AE release build (one DLL), whatever the tree was last configured for.
    xmake f -c -P $neutral.Root -y -p windows -a x64 -m release --vs=2022 --skyrim_se=y --skyrim_ae=y --skyrim_vr=n
    if ($LASTEXITCODE -ne 0) { throw 'configure failed' }
    xmake build -P $neutral.Root -y fetchtest
    if ($LASTEXITCODE -ne 0) { throw 'fetchtest build failed' }
    xmake run -P $neutral.Root fetchtest
    if ($LASTEXITCODE -ne 0) { throw 'fetchtest failed' }
    xmake build -r -P $neutral.Root -y KeyboardBufferCrashFix
    if ($LASTEXITCODE -ne 0) { throw 'build failed' }
} finally {
    Pop-Location
    Exit-NeutralPaths $neutral
}
if ([IO.File]::ReadAllText($lockPath).Replace("`r`n", "`n") -ne $lockBefore) {
    throw 'the build changed xmake-requires.lock (a package recipe re-pin): commit it on purpose with its reason, or restore it'
}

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
Copy-Item (Join-Path $root 'CHANGELOG.md') (Join-Path $plugins 'KeyboardBufferCrashFix-CHANGELOG.md')
Copy-Item (Join-Path $root 'LICENSE') (Join-Path $plugins 'KeyboardBufferCrashFix-LICENSE.txt')
Copy-Item (Join-Path $root 'EXCEPTIONS.md') (Join-Path $plugins 'KeyboardBufferCrashFix-EXCEPTIONS.md')
Copy-Item (Join-Path $root 'THIRD_PARTY_NOTICES.txt') (Join-Path $plugins 'KeyboardBufferCrashFix-THIRD_PARTY_NOTICES.txt')

$zip = Join-Path $root "dist\$name.zip"
if (Test-Path $zip) { Remove-Item -Force $zip }
& "$env:SystemRoot\System32\tar.exe" -a -cf $zip -C $stage SKSE
if ($LASTEXITCODE -ne 0) { throw 'zip failed' }

# No local paths in the DLL or the PDB: release zips keep the PDB, with neutral paths only.
# The checker is in the DovahSuite PO folder beside the repo, or beside a parent folder when building from a worktree.
$pdbpaths = $null
for ($dir = Split-Path -Parent $root; $dir; $dir = Split-Path -Parent $dir) {
    $candidate = Join-Path $dir 'DovahSuite PO\tools\po\pdbpaths.py'
    if (Test-Path -LiteralPath $candidate) { $pdbpaths = $candidate; break }
}
if (-not $pdbpaths) { throw "no DovahSuite PO\tools\po\pdbpaths.py beside the repo or a parent folder; $zip is not a release" }
& python -I $pdbpaths $zip
if ($LASTEXITCODE -ne 0) { throw "local paths in the DLL or PDB: see the list above; $zip is not a release" }

$hash = (Get-FileHash -Algorithm SHA256 $dll.FullName).Hash
Write-Host "Packaged: $zip"
Write-Host "DLL $($dll.VersionInfo.FileVersion), SHA-256 $hash (built after $started)"
