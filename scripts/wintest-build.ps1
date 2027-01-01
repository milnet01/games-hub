# Build and test the Windows leg on the wintest box. Driven by
# scripts/wintest-ci.sh, which ships the tree over and invokes this.
#
# Only Configure's flags are read from ci.yml (see -Defines below), for the
# same reason scripts/local-ci.sh reads its steps out of the workflow: a
# hand-written mirror of a pipeline drifts, and then passes locally for a build
# that fails on GitHub. The Configure, Build and Test commands themselves are
# written out in the batch file below, in the same order as ci.yml's. What this
# script supplies is the ENVIRONMENT those commands run in, which on the runner
# comes from two scripts:
#
#   scripts/setup-msvc.ps1     -> vcvarsall.bat x64, found with vswhere
#   scripts/install-qt.py      -> Qt under $RUNNER_TEMP\Qt, with its bin on PATH
#                                 (this box sets CMAKE_PREFIX_PATH itself)
#
# The toolchain it expects is what GHUB-0091 installed: MSVC x64 from VS 2022
# Build Tools, Qt msvc2022_64 under C:\Qt\<QtVersion>, and CMake + Ninja under
# C:\devtools. Every one of those is checked before anything is built, because a
# missing piece otherwise surfaces as a confusing CMake error much later.
# -Defines is every -D flag on ci.yml's Configure line, with the Windows matrix
# row filled in, as NAME=VALUE,NAME=VALUE. wintest-ci.sh reads it out of the
# workflow; neither script restates it. A hand copy here drifted twice, each
# time returning green for a build the runner would have built differently:
# werror off (GHUB-0185), then the self-updater left out (GHUB-0235).
# -QtVersion is ci.yml's QT_VERSION, read by wintest-ci.sh; a Qt the box does
# not have refuses the run rather than building against another one.
param([string]$Src = 'C:\gameshub', [Parameter(Mandatory)][string]$Defines,
      [Parameter(Mandatory)][string]$QtVersion)
$ErrorActionPreference = 'Stop'

# The same shape wintest-ci.sh enforces. Checked again here because each value
# is pasted into a batch file below, where a stray character would be a command.
$flags = foreach ($d in $Defines.Split(',')) {
    if ($d -notmatch '^[A-Za-z_][A-Za-z0-9_]*(:[A-Z]+)?=[A-Za-z0-9_.-]+$') {
        Write-Error "not a NAME=VALUE CMake flag: '$d'"; exit 2
    }
    "-D$d"
}
$flags = $flags -join ' '
if ($QtVersion -notmatch '^[0-9]+\.[0-9]+\.[0-9]+$') { Write-Error "not a Qt version: '$QtVersion'"; exit 2 }

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) { Write-Error "vswhere not found -- no Visual Studio installer on this box"; exit 2 }
# The same vswhere flags and the same batch file as scripts/setup-msvc.ps1, so
# this box finds the toolchain the runner finds.
$inst = & $vswhere -latest -products '*' `
                   -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
                   -property installationPath
if (-not $inst) { Write-Error "no MSVC x64 toolchain installed"; exit 2 }
$vcvars = Join-Path $inst 'VC\Auxiliary\Build\vcvarsall.bat'

$cmakeExe = Get-ChildItem 'C:\devtools\cmake' -Filter 'cmake.exe' -Recurse -ErrorAction SilentlyContinue |
            Select-Object -First 1
if (-not $cmakeExe) { Write-Error "cmake not found under C:\devtools\cmake"; exit 2 }
$cmakeBin = $cmakeExe.DirectoryName
$ninjaBin = 'C:\devtools\ninja'
$qt = "C:\Qt\$QtVersion\msvc2022_64"

foreach ($p in @($vcvars, "$ninjaBin\ninja.exe", "$qt\bin\Qt6Core.dll", $Src)) {
    if (-not (Test-Path $p)) { Write-Error "missing: $p"; exit 2 }
}

Write-Output "MSVC : $inst"
Write-Output "Qt   : $qt"
Write-Output "CMake: $cmakeBin"

# Archive timestamps can be older than the objects from a different commit.
$incoming = Join-Path $Src 'build\incoming'
function Sync-Source([string]$From, [string]$To) {
    Get-ChildItem -LiteralPath $To -Force | ForEach-Object {
        if ($To -eq $Src -and $_.Name -eq 'build') { return }
        $type = if ($_.PSIsContainer) { 'Container' } else { 'Leaf' }
        if (-not (Test-Path -LiteralPath (Join-Path $From $_.Name) -PathType $type)) {
            Remove-Item -LiteralPath $_.FullName -Recurse -Force
        }
    }
    Get-ChildItem -LiteralPath $From -Force | ForEach-Object {
        $dest = Join-Path $To $_.Name
        if ($_.PSIsContainer) {
            New-Item -ItemType Directory -Force -Path $dest | Out-Null
            Sync-Source $_.FullName $dest
        } elseif (!(Test-Path -LiteralPath $dest) -or
                  (Get-FileHash -LiteralPath $_.FullName).Hash -ne (Get-FileHash -LiteralPath $dest).Hash) {
            Copy-Item -LiteralPath $_.FullName -Destination $dest -Force
            [IO.File]::SetLastWriteTimeUtc($dest, [DateTime]::UtcNow)
        }
    }
}
if (!(Test-Path -LiteralPath "$incoming\CMakeLists.txt")) { throw "Missing staged source at $incoming" }
Sync-Source $incoming $Src

$stamp = Join-Path $Src 'build\wintest-config.txt'
$configuration = "$QtVersion|$Defines"
$fresh = ''
if (!(Test-Path $stamp) -or (Get-Content -LiteralPath $stamp -Raw) -cne $configuration) {
    $fresh = '--fresh'
    if (Test-Path $stamp) { Remove-Item -LiteralPath $stamp }
}

# vcvars64 sets its variables in one cmd session and nowhere else, so the whole
# recipe has to run as a single batch file rather than as separate calls.
$bat = @"
@echo off
call "$vcvars" x64 >nul || exit /b 1
set "PATH=$cmakeBin;$ninjaBin;$qt\bin;%PATH%"
set "CMAKE_PREFIX_PATH=$qt"
cd /d "$Src" || exit /b 1
echo === Configure
echo cmake $fresh -S . -B build -G Ninja $flags
cmake $fresh -S . -B build -G Ninja $flags || exit /b 1
echo === Build
cmake --build build || exit /b 1
echo === Test
ctest --test-dir build --output-on-failure || exit /b 1
echo === Windows leg passed
"@
$batPath = Join-Path $env:TEMP 'wintest-build.bat'
Set-Content -Path $batPath -Value $bat -Encoding ASCII
& cmd /c $batPath
if ($LASTEXITCODE -eq 0) {
    Set-Content -LiteralPath $stamp -Value $configuration -NoNewline -Encoding ASCII
}
exit $LASTEXITCODE
