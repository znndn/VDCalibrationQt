param(
    [ValidateSet("Debug", "Release")]
    [string]$Config = "Debug",
    [switch]$ConfigureOnly,
    [switch]$Reconfigure,
    [switch]$SmokeTest,
    [switch]$OfflineOnly,
    [ValidatePattern('^[A-Za-z0-9_-]+$')]
    [string]$BuildSuffix,
    [switch]$Deploy
)

$ErrorActionPreference = "Stop"

$projectRoot = Split-Path -Parent $PSScriptRoot
$preset = $Config.ToLowerInvariant()
$outputName = if ($OfflineOnly) { "offline-$preset" } else { $preset }
if ($BuildSuffix) { $outputName += "-$BuildSuffix" }
$buildDir = Join-Path $projectRoot "build\$outputName"
$vcvars = if ($env:VD_VCVARS) { $env:VD_VCVARS } else { "C:\BuildTools\VS2022\VC\Auxiliary\Build\vcvars64.bat" }
$qtRoot = if ($env:VD_QT_ROOT) { $env:VD_QT_ROOT } else { "C:\Qt\6.9.3\msvc2022_64" }
$qtBin = Join-Path $qtRoot "bin"

if (-not (Test-Path -LiteralPath $vcvars)) {
    throw "MSVC vcvars64.bat not found at: $vcvars"
}

$env:PATH = "$qtBin;$env:PATH"

$cmds = @()
if ($Reconfigure -or -not (Test-Path -LiteralPath (Join-Path $buildDir "CMakeCache.txt"))) {
    $offlineFlag = if ($OfflineOnly) { 'ON' } else { 'OFF' }
    $cmds += "cmake --preset $preset -B `"$buildDir`" -DVD_OFFLINE_ONLY=$offlineFlag -DCMAKE_PREFIX_PATH=`"$qtRoot`""
}
if (-not $ConfigureOnly) {
    $cmds += "cmake --build `"$buildDir`""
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

$exe = Join-Path $buildDir "bin\VDCalibrationQt.exe"

if ($SmokeTest) {
    if (-not (Test-Path -LiteralPath $exe)) {
        throw "Executable not found: $exe"
    }
    Write-Host "[build.ps1] Running offscreen smoke test..."
    $smokeArgs = '-platform offscreen --smoke-test'
    if ($OfflineOnly) { $smokeArgs += ' --require-offline' }
    $process = Start-Process -FilePath $exe -ArgumentList $smokeArgs -WindowStyle Hidden -Wait -PassThru
    if ($process.ExitCode -ne 0) { throw "Smoke failed: $($process.ExitCode)" }
    Write-Host "[build.ps1] Smoke test PASSED."
}

if ($Deploy) {
    if (-not (Test-Path -LiteralPath $exe)) {
        throw "Executable not found: $exe"
    }
    $windeployqt = Join-Path $qtBin "windeployqt.exe"
    $deployFlag = if ($Config -eq "Debug") { "--debug" } else { "--release" }
    Write-Host "[build.ps1] Deploying Qt runtime ($deployFlag)..."
    & $windeployqt $deployFlag --no-translations --no-compiler-runtime --no-opengl-sw --no-system-dxc-compiler --no-system-d3d-compiler $exe
    if ($LASTEXITCODE -ne 0) {
        exit $LASTEXITCODE
    }
    $offscreen = if ($Config -eq 'Debug') { 'qoffscreend.dll' } else { 'qoffscreen.dll' }
    Copy-Item -LiteralPath "$qtRoot\plugins\platforms\$offscreen" -Destination "$buildDir\bin\platforms" -Force
    Write-Host "[build.ps1] Deploy DONE."
}
