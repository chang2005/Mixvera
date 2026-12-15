# Runs every Mixvera test target the same way CTest does.
#
# Running the test binaries by hand from the build root loads the deployed
# Qt6Core.dll that sits there for packaging, and that copy resolves the Qt
# plugin prefix to <build>/plugins, which does not exist. Qt then aborts with
# "no Qt platform plugin could be initialized" in a modal dialog, and a modal
# dialog in a headless run looks exactly like a hang. CTest avoids it by
# prepending the real Qt bin directory to PATH, so this script just drives
# CTest instead of the binaries.
#
# Do not force QT_QPA_PLATFORM=offscreen here. CTest already sets it for the
# targets that do not need a desktop, and mixvera_media_tests captures the
# actual screen: under an offscreen platform the capture is all black and
# compositorRendersCapturedSource fails for a reason unrelated to the code.
[CmdletBinding()]
param(
    [string]$BuildDir = (Join-Path $PSScriptRoot '..\build\mingw'),
    [string]$Filter = '',
    [switch]$Verbose
)

$ErrorActionPreference = 'Stop'
$BuildDir = (Resolve-Path $BuildDir).Path

$arguments = @('--output-on-failure', '--test-dir', $BuildDir)
if ($Filter) { $arguments += @('-R', $Filter) }
if ($Verbose) { $arguments += '-V' }

Push-Location $BuildDir
try {
    & ctest @arguments
    exit $LASTEXITCODE
}
finally {
    Pop-Location
}
