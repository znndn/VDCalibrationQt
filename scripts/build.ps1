param(
    [ValidateSet("Debug", "Release")]
    [string]$Config = "Debug",
    [switch]$ConfigureOnly,
    [switch]$Reconfigure,
    [switch]$SmokeTest,
    [switch]$Deploy
)

$ErrorActionPreference = "Stop"

$projectRoot = Split-Path -Parent $PSScriptRoot
$preset = $Config.ToLowerInvariant()
$buildDir = Join-Path $projectRoot "build\$preset"
$vcvars = "C:\BuildTools\VS2022\VC\Auxiliary\Build\vcvars64.bat"
$qtBin = "C:\Qt\6.9.3\msvc2022_64\bin"

if (-not (Test-Path -LiteralPath $vcvars)) {
    throw "MSVC vcvars64.bat not found at: $vcvars"
}

$env:PATH = "$qtBin;$env:PATH"

$cmds = @()
if ($Reconfigure -or -not (Test-Path -LiteralPath (Join-Path $buildDir "CMakeCache.txt"))) {
    $cmds += "cmake --preset $preset"
}
if (-not $ConfigureOnly) {
    $cmds += "cmake --build --preset $preset"
}

if ($cmds.Count -gt 0) {
    $joined = $cmds -join " && "
    $fullCmd = "chcp 65001 >nul && call `"$vcvars`" >nul && cd /d `"$projectRoot`" && $joined"
    Write-Host "[build.ps1] Running: $joined"
    cmd /c $fullCmd
    if ($LASTEXITCODE -ne 0) {
        exit $LASTEXITCODE
    }
}

$exe = Join-Path $buildDir "VDCalibrationQt.exe"

if ($SmokeTest) {
    if (-not (Test-Path -LiteralPath $exe)) {
        throw "Executable not found: $exe"
    }
    $env:QT_QPA_PLATFORM = "offscreen"
    Write-Host "[build.ps1] Running offscreen smoke test..."
    & $exe --smoke-test
    if ($LASTEXITCODE -ne 0) {
        exit $LASTEXITCODE
    }
    Write-Host "[build.ps1] Smoke test PASSED."
}

if ($Deploy) {
    if (-not (Test-Path -LiteralPath $exe)) {
        throw "Executable not found: $exe"
    }
    $windeployqt = Join-Path $qtBin "windeployqt.exe"
    $deployFlag = if ($Config -eq "Debug") { "--debug" } else { "--release" }
    Write-Host "[build.ps1] Deploying Qt runtime ($deployFlag)..."
    & $windeployqt $deployFlag --no-translations $exe
    if ($LASTEXITCODE -ne 0) {
        exit $LASTEXITCODE
    }
    Write-Host "[build.ps1] Deploy DONE."
}
