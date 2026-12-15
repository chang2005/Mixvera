<#
.SYNOPSIS
    Builds the portable Windows package for Mixvera.

.DESCRIPTION
    Copies the freshly built executable into build\dist\Mixvera-<version>-windows-x64,
    runs windeployqt with the compiler runtime enabled, and zips the result.

    --compiler-runtime is mandatory: without it the MinGW runtime
    (libgcc_s_seh-1.dll, libstdc++-6.dll, libwinpthread-1.dll) is left out and the
    package fails to start on a machine that has no MinGW toolchain installed.

.PARAMETER QtBin
    Directory that contains windeployqt.exe. Defaults to D:\Qt\6.8.3\mingw_64\bin.

.PARAMETER BuildDir
    CMake build directory that holds Mixvera.exe. Defaults to build\mingw.

.PARAMETER SkipBuild
    Package the existing executable without running the build first.

.PARAMETER Ffmpeg
    ffmpeg.exe to bundle as ffmpeg\bin\ffmpeg.exe, or the directory containing
    it. Without it the package relies on ffmpeg being installed on the target
    machine, which disables recording, streaming, DVD and MultiCorder there.

.PARAMETER NoSmokeTest
    Skip the launch check that runs the packaged executable with a stripped
    PATH (the check catches missing runtime DLLs before the zip is published).

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File scripts\package.ps1

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File scripts\package.ps1 -Ffmpeg C:\ffmpeg\bin\ffmpeg.exe
#>
[CmdletBinding()]
param(
    [string]$QtBin = 'D:\Qt\6.8.3\mingw_64\bin',
    [string]$BuildDir = '',
    [string]$Ffmpeg = '',
    [switch]$SkipBuild,
    [switch]$NoSmokeTest
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
if (-not $BuildDir) { $BuildDir = Join-Path $root 'build\mingw' }

# --- version comes from the top-level CMakeLists.txt -------------------------
$cmake = Get-Content (Join-Path $root 'CMakeLists.txt') -Raw
if ($cmake -notmatch 'project\s*\(\s*Mixvera\s+VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)') {
    throw 'Could not read the project version from CMakeLists.txt'
}
$version = $Matches[1]
$name = "Mixvera-$version-windows-x64"
$dist = Join-Path $root "build\dist\$name"

Write-Host "== Mixvera $version ==" -ForegroundColor Cyan

# --- build -------------------------------------------------------------------
if (-not $SkipBuild) {
    $env:PATH = "D:\Qt\Tools\mingw1310_64\bin;$QtBin;$env:PATH"
    Push-Location $BuildDir
    try {
        & cmake --build . --config Release
        if ($LASTEXITCODE -ne 0) { throw "cmake --build failed ($LASTEXITCODE)" }
    } finally { Pop-Location }
}

$exe = Join-Path $BuildDir 'Mixvera.exe'
if (-not (Test-Path $exe)) { throw "Missing executable: $exe" }

# --- stage -------------------------------------------------------------------
if (Test-Path $dist) { Remove-Item $dist -Recurse -Force }
New-Item -ItemType Directory -Path $dist | Out-Null
Copy-Item $exe (Join-Path $dist 'Mixvera.exe')
foreach ($doc in 'README.md', 'README.en.md', 'CHANGELOG.md', 'CHANGELOG.en.md',
                'THIRD_PARTY_NOTICES.md', 'THIRD_PARTY_NOTICES.en.md') {
    $src = Join-Path $root $doc
    if (Test-Path $src) { Copy-Item $src (Join-Path $dist $doc) }
}
# The READMEs link into docs/, so ship it or every link in the packaged copy
# is dead. Screenshots live there too; 6 MB is nothing next to the Qt runtime.
$docsDir = Join-Path $root 'docs'
if (Test-Path $docsDir) {
    Copy-Item $docsDir (Join-Path $dist 'docs') -Recurse
}

# --- deploy Qt + compiler runtime -------------------------------------------
$deploy = Join-Path $QtBin 'windeployqt.exe'
if (-not (Test-Path $deploy)) { throw "Missing windeployqt: $deploy" }
& $deploy --release --no-translations --compiler-runtime --dir $dist (Join-Path $dist 'Mixvera.exe')
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed ($LASTEXITCODE)" }

# qt.conf pins Qt to the shipped plugins even when another Qt application has
# left QT_PLUGIN_PATH or a conflicting Qt in the registry.
@"
[Paths]
Prefix = .
Plugins = .
Translations = .
"@ | Set-Content -Path (Join-Path $dist 'qt.conf') -Encoding ASCII

# QML debugging plugins are not needed by a Widgets application.
foreach ($extra in 'qmltooling', 'qml') {
    $path = Join-Path $dist $extra
    if (Test-Path $path) { Remove-Item $path -Recurse -Force }
}

# --- bundle ffmpeg -----------------------------------------------------------
# Recording, streaming, DVD playback and MultiCorder all shell out to ffmpeg.
# A machine without it installed loses those features, so ship it when asked.
if ($Ffmpeg) {
    # Accept either the executable or the directory that holds it, so
    # -Ffmpeg C:\ffmpeg\bin works as well as -Ffmpeg C:\ffmpeg\bin\ffmpeg.exe.
    if (Test-Path $Ffmpeg -PathType Container) {
        $Ffmpeg = Join-Path $Ffmpeg 'ffmpeg.exe'
    }
    if (-not (Test-Path $Ffmpeg)) { throw "Missing ffmpeg: $Ffmpeg" }
    $ffDir = Join-Path $dist 'ffmpeg\bin'
    New-Item -ItemType Directory -Path $ffDir -Force | Out-Null
    Copy-Item $Ffmpeg (Join-Path $ffDir 'ffmpeg.exe')
    $ffprobe = Join-Path (Split-Path -Parent $Ffmpeg) 'ffprobe.exe'
    if (Test-Path $ffprobe) { Copy-Item $ffprobe (Join-Path $ffDir 'ffprobe.exe') }
    $ffLicense = Join-Path (Split-Path -Parent (Split-Path -Parent $Ffmpeg)) 'LICENSE'
    if (Test-Path $ffLicense) { Copy-Item $ffLicense (Join-Path $ffDir 'FFMPEG-LICENSE.txt') }
    Write-Host "Bundled ffmpeg: $Ffmpeg" -ForegroundColor Cyan
} else {
    Write-Host 'No -Ffmpeg given: recording/streaming need ffmpeg on PATH.' -ForegroundColor Yellow
}

# --- verify ------------------------------------------------------------------
$required = 'Qt6Core.dll', 'Qt6Widgets.dll', 'platforms\qwindows.dll'
$missing = $required | Where-Object { -not (Test-Path (Join-Path $dist $_)) }
if ($missing) { throw "Package is incomplete, missing: $($missing -join ', ')" }

$objdump = 'D:\Qt\Tools\mingw1310_64\bin\objdump.exe'
if (Test-Path $objdump) {
    $present = @{}
    Get-ChildItem $dist -Recurse -Filter *.dll | ForEach-Object { $present[$_.Name.ToLower()] = $true }
    $present['mixvera.exe'] = $true
    $system = '^(api-ms-|ext-ms-)|\.dll$'
    $unresolved = @{}
    Get-ChildItem $dist -Recurse -Include *.exe, *.dll | ForEach-Object {
        $lines = & $objdump -p $_.FullName 2>$null | Select-String 'DLL Name:'
        foreach ($line in $lines) {
            $dep = ($line.Line -replace '.*DLL Name:\s*', '').Trim()
            $key = $dep.ToLower()
            if ($present.ContainsKey($key)) { continue }
            if ($dep -match $system -and $dep -match '^(api-ms-win|kernel32|user32|gdi32|shell32|ole32|oleaut32|advapi32|ws2_32|winmm|msvcrt|imm32|dwmapi|uxtheme|comdlg32|version|shlwapi|rpcrt4|setupapi|cfgmgr32|d3d9|d3d11|dxgi|dwrite|propsys|bcrypt|ncrypt|crypt32|secur32|iphlpapi|dnsapi|mpr|netapi32|authz|winhttp|wtsapi32|userenv|shcore|dbghelp|imagehlp|evr|mf|mfplat|mfreadwrite|dxva2|opengl32|glu32|comctl32|msimg32|powrprof|psapi|winspool|wldap32|normaliz|dcomp|twinapi|onecore|wevtapi|pdh|avrt|oleacc|hid|bluetoothapis|bthprops|d3dcompiler_47|wintrust|ntdll|d2d1|avicap32)') { continue }
            if (-not $unresolved.ContainsKey($dep)) { $unresolved[$dep] = @() }
            $unresolved[$dep] += $_.Name
        }
    }
    if ($unresolved.Count) {
        Write-Host 'Unresolved imports (check these by hand):' -ForegroundColor Yellow
        $unresolved.GetEnumerator() | Sort-Object Name | ForEach-Object {
            Write-Host ("  {0}  <- {1}" -f $_.Key, ($_.Value -join ', '))
        }
    } else {
        Write-Host 'All non-system imports resolve inside the package.' -ForegroundColor Green
    }
}

# --- smoke test --------------------------------------------------------------
# Launch the staged copy with a PATH that contains no Qt, no MinGW and no
# ffmpeg. Anything missing shows up here instead of on the user's other PC.
if (-not $NoSmokeTest) {
    $probe = Join-Path ([System.IO.Path]::GetTempPath()) ("mixvera-smoke-{0}.png" -f $PID)
    if (Test-Path $probe) { Remove-Item $probe -Force }
    $savedPath = $env:PATH
    $savedPluginPath = $env:QT_PLUGIN_PATH
    $savedPlatformPath = $env:QT_QPA_PLATFORM_PLUGIN_PATH
    try {
        $env:PATH = "$env:SystemRoot\system32;$env:SystemRoot;$env:SystemRoot\System32\Wbem"
        $env:QT_PLUGIN_PATH = $null
        $env:QT_QPA_PLATFORM_PLUGIN_PATH = $null
        # System.Diagnostics.Process rather than Start-Process: the latter's
        # -PassThru object loses ExitCode when the child exits quickly.
        $psi = New-Object System.Diagnostics.ProcessStartInfo
        $psi.FileName = Join-Path $dist 'Mixvera.exe'
        $psi.Arguments = '--screenshot "{0}" --no-restore --screenshot-delay 1200' -f $probe
        $psi.WorkingDirectory = $dist
        $psi.UseShellExecute = $false
        $psi.RedirectStandardOutput = $true
        $psi.RedirectStandardError = $true
        $proc = [System.Diagnostics.Process]::Start($psi)
        # A broken package can sit forever on a dialog nobody sees, so the wait
        # is bounded and the process is killed rather than trusted to exit. The
        # streams are drained afterwards, once the pipes are closed; the smoke
        # run writes far too little to fill the pipe buffer.
        if (-not $proc.WaitForExit(60000)) {
            $proc.Kill()
            $proc.WaitForExit()
            Write-Host '--- stderr ---' -ForegroundColor Red
            Write-Host $proc.StandardError.ReadToEnd()
            throw 'Smoke test timed out after 60s; the package hangs instead of exiting.'
        }
        $proc.WaitForExit()
        $stdout = $proc.StandardOutput.ReadToEnd()
        $stderr = $proc.StandardError.ReadToEnd()
        if ($proc.ExitCode -ne 0 -or -not (Test-Path $probe)) {
            Write-Host '--- stdout ---' -ForegroundColor Red
            Write-Host $stdout
            Write-Host '--- stderr ---' -ForegroundColor Red
            Write-Host $stderr
            throw "Smoke test failed (exit $($proc.ExitCode)); the package cannot start on a clean machine."
        }
        Write-Host 'Smoke test passed: the package starts with no Qt or MinGW on PATH.' -ForegroundColor Green
    } finally {
        $env:PATH = $savedPath
        $env:QT_PLUGIN_PATH = $savedPluginPath
        $env:QT_QPA_PLATFORM_PLUGIN_PATH = $savedPlatformPath
        if (Test-Path $probe) { Remove-Item $probe -Force }
    }
}

# --- zip ---------------------------------------------------------------------
$zip = Join-Path $root "build\dist\$name.zip"
if (Test-Path $zip) { Remove-Item $zip -Force }
Compress-Archive -Path (Join-Path $dist '*') -DestinationPath $zip -CompressionLevel Optimal
$size = [math]::Round((Get-Item $zip).Length / 1MB, 1)
Write-Host "Package: $zip ($size MB)" -ForegroundColor Cyan
Write-Host "Staged:  $dist"
