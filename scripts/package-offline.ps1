# Package a deployed -OfflineOnly Release, then test the actual ZIP outside the build tree.
[CmdletBinding()]
param([string]$CrtDir, [string]$Dumpbin)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root 'build\offline-release'
$bin = Join-Path $build 'bin'
$tag = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
$name = "VDCalibrationQt-offline-x64-$tag"
$check = Join-Path $root "local\package-test-$tag"
$stage = Join-Path $check 'stage'
$archive = Join-Path $root "dist\$name.zip"
if (!(Select-String -LiteralPath "$build\CMakeCache.txt" -Quiet -Pattern '^VD_OFFLINE_ONLY:BOOL=ON$')) {
    throw 'Build with -Config Release -OfflineOnly -Deploy first.'
}
$vcvars = if ($env:VD_VCVARS) { $env:VD_VCVARS } else { 'C:\BuildTools\VS2022\VC\Auxiliary\Build\vcvars64.bat' }
$vc = Split-Path (Split-Path (Split-Path $vcvars))
if (!$CrtDir) {
    $CrtDir = (Get-ChildItem "$vc\Redist\MSVC\*\x64\Microsoft.VC*.CRT" -Directory |
        Sort-Object FullName -Descending | Select-Object -First 1).FullName
}
if (!$Dumpbin) {
    $Dumpbin = (Get-ChildItem "$vc\Tools\MSVC\*\bin\Hostx64\x64\dumpbin.exe" |
        Sort-Object FullName -Descending | Select-Object -First 1).FullName
}
if (!$CrtDir -or !$Dumpbin) { throw 'Specify -CrtDir and -Dumpbin for the x64 MSVC toolset.' }

# Copy from an explicit list. Test programs, live recorder, logs and user data never enter staging.
New-Item -Type Directory -Path $check, $stage, "$stage\platforms" | Out-Null
foreach ($file in 'VDCalibrationQt.exe','vdtool.exe','Qt6Core.dll','Qt6Gui.dll','Qt6Widgets.dll',
                  'Qt6Network.dll','Qt6SerialPort.dll','platforms\qoffscreen.dll','platforms\qwindows.dll') {
    Copy-Item -LiteralPath "$bin\$file" -Destination "$stage\$file"
}
$files = Get-ChildItem -LiteralPath $stage -File -Recurse
$dependencies = & $Dumpbin /NOLOGO /DEPENDENTS $files.FullName
if ($LASTEXITCODE) { throw 'Cannot inspect dependencies' }
$crt = $dependencies | ForEach-Object { $_.Trim() } |
    Where-Object { $_ -match '^(msvcp|vcruntime|concrt)\d+(_\w+)?\.dll$' } | Sort-Object -Unique
if (!$crt) { throw 'MSVC Release runtime not detected' }
foreach ($dll in $crt) {
    Copy-Item -LiteralPath "$CrtDir\$dll" -Destination $stage
}
Write-Host "App-local CRT: $crt"
Set-Content -LiteralPath "$stage\qt.conf" -Encoding ascii -Value @('[Paths]','Prefix=.','Plugins=.')
Copy-Item -LiteralPath "$root\docs\DEMO.md" -Destination "$stage\README.txt"

function Invoke-DemoGui([string]$Arguments) {
    $process = Start-Process -FilePath "$check\app\VDCalibrationQt.exe" -WorkingDirectory $check `
        -WindowStyle Hidden -PassThru -ArgumentList "$Arguments --require-offline"
    if (!$process.WaitForExit(30000)) {
        $process.Kill()
        throw "GUI timed out for $Arguments"
    }
    if ($process.ExitCode -ne 0) { throw "GUI exit $($process.ExitCode) for $Arguments" }
}
$keys = 'PATH','QT_PLUGIN_PATH','QT_QPA_PLATFORM_PLUGIN_PATH','QT_QPA_PLATFORM','QTDIR'
$saved = @{}
foreach ($key in $keys) { $saved[$key] = [Environment]::GetEnvironmentVariable($key) }
try {
    $env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
    $env:QT_PLUGIN_PATH = $null
    $env:QT_QPA_PLATFORM_PLUGIN_PATH = $null
    $env:QTDIR = $null
    & "$stage\vdtool.exe" fixture "$stage\examples"
    if ($LASTEXITCODE) { throw 'Failed to generate synthetic recordings' }
    Compress-Archive -Path "$stage\*" -DestinationPath "$check\$name.zip"
    Expand-Archive -LiteralPath "$check\$name.zip" -DestinationPath "$check\app"
    $env:QT_QPA_PLATFORM = 'windows'
    Invoke-DemoGui '--smoke-test'
    $env:QT_QPA_PLATFORM = 'offscreen'
    Invoke-DemoGui '--smoke-test'
    $tool = "$check\app\vdtool.exe"
    foreach ($task in 'acc','mag','repairMag') {
        $recording = "$check\app\examples\$task.vdr"
        Invoke-DemoGui "--replay-test app\examples\$task.vdr ui-$task"
        & $tool replay $recording "$check\cli-$task" | Out-Null
        if ($LASTEXITCODE) { throw "Replay failed for $task" }
        foreach ($item in "$task.mask.csv","$($task)_1.params.csv","$($task)_4.params.csv") {
            if ((Get-FileHash "$check\cli-$task\$item").Hash -ne (Get-FileHash "$check\ui-$task\$item").Hash) {
                throw "GUI and CLI differ on $item"
            }
        }
        if (!(Test-Path -LiteralPath "$check\ui-$task\replay.png")) { throw 'No replay screenshot' }
        if ($task -ne 'acc') {
            & $tool mag-stride $recording "$check\stride-$task" | Out-Null
            if ($LASTEXITCODE) { throw "MAG comparison failed for $task" }
            $expected = if ($task -eq 'mag') { 'different=2664 ' } else { 'different=0 ' }
            if (!(Select-String -LiteralPath "$check\stride-$task\mag-stride.txt" -Quiet -SimpleMatch $expected)) {
                throw "Unexpected selection for $task"
            }
        }
    }
    New-Item -Type Directory -Path "$root\dist" -Force | Out-Null
    Copy-Item -LiteralPath "$check\$name.zip" -Destination $archive
    Write-Host "Verified archive: $archive"
    Write-Host "SHA256: $((Get-FileHash -LiteralPath $archive).Hash)"
    Write-Host "Local verification: $check"
} finally {
    foreach ($key in $keys) { [Environment]::SetEnvironmentVariable($key, $saved[$key]) }
}
