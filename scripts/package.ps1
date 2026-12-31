# Use a separate, explicitly selected build tree. Never include a profile, MATLAB sources or user data.
[CmdletBinding()]
param([string]$CrtDir, [string]$Dumpbin, [string]$Eigen=$env:VD_EIGEN_DIR, [switch]$Field,
      [ValidatePattern('^[A-Za-z0-9_-]+$')][string]$BuildSuffix)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$kind = if($Field){'field'}else{'offline'}
$build = if($Field){Join-Path $root 'build\release'}else{Join-Path $root 'build\offline-release'}
if ($BuildSuffix) { $build += "-$BuildSuffix" }
$bin = Join-Path $build 'bin'
$tag = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
$name = "VDCalibrationQt-$kind-x64-$tag"
$check = Join-Path $root "local\package-test-$tag"
$stage = Join-Path $check 'stage'
$archive = Join-Path $root "dist\$name.zip"
$expected = if($Field){'OFF'}else{'ON'}
if (!(Select-String -LiteralPath "$build\CMakeCache.txt" -Quiet -Pattern "^VD_OFFLINE_ONLY:BOOL=$expected$")) {
    throw "Expected $kind Release, build with -Deploy first."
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
$guide = if($Field){'QUICKSTART'}else{'DEMO'}
Copy-Item -LiteralPath "$root\docs\$guide.md" -Destination "$stage\README.txt"
Copy-Item -LiteralPath "$root\docs\NOTICE.md" -Destination $stage
$qt=if($env:VD_QT_ROOT){$env:VD_QT_ROOT}else{'C:\Qt\6.9.3\msvc2022_64'}
if(!$Eigen){
    $Eigen=@("$root\build\deps\eigen-3.4.0","$build\_deps\eigen_headers-src") |
        Where-Object { Test-Path -LiteralPath "$_\COPYING.MPL2" } | Select-Object -First 1
}
if(!$Eigen){throw 'Supply -Eigen pointing to the Eigen source with COPYING.MPL2'}
New-Item -ItemType Directory -Path "$stage\licenses" | Out-Null
Copy-Item -Path "$Eigen\COPYING.*" -Destination "$stage\licenses"
Copy-Item -Path "$qt\sbom\qtbase-*.spdx","$qt\sbom\qtserialport-*.spdx" -Destination "$stage\licenses"
$licenses=@{'GPL-3.0-only.txt'='8CEB4B9EE5ADEDDE47B31E975C1D90C73AD27B6B165A1DCD80C7C545EB65B903'
            'LGPL-3.0-only.txt'='DA7EABB7BAFDF7D3AE5E9F223AA5BDC1EECE45AC569DC21B3B037520B4464768'}
New-Item -Type Directory -Force -Path "$root\build\deps\qt-licenses" | Out-Null
foreach($file in $licenses.Keys){
    $local="$root\build\deps\qt-licenses\$file"
    if(!(Test-Path -LiteralPath $local)){Invoke-WebRequest -Uri "https://raw.githubusercontent.com/qt/qtbase/v6.9.3/LICENSES/$file" -OutFile $local}
    if((Get-FileHash -LiteralPath $local).Hash -ne $licenses[$file]){throw "Unexpected license hash $file"}
    Copy-Item -LiteralPath $local -Destination "$stage\licenses"
}

function Invoke-DemoGui([string]$Arguments) {
    if(!$Field){$Arguments+=' --require-offline'}
    $process = Start-Process -FilePath "$check\app\VDCalibrationQt.exe" -WorkingDirectory $check `
        -WindowStyle Hidden -PassThru -ArgumentList $Arguments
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
    & "$stage\vdtool.exe" example "$check\synthetic" | Out-Null
    if ($LASTEXITCODE) { throw 'Failed to generate synthetic recordings' }
    New-Item -ItemType Directory -Path "$stage\examples" | Out-Null
    Copy-Item -Path "$check\synthetic\*.vdr","$check\synthetic\chunks.mat" -Destination "$stage\examples"
    Compress-Archive -Path "$stage\*" -DestinationPath "$check\$name.zip"
    Expand-Archive -LiteralPath "$check\$name.zip" -DestinationPath "$check\app"
    $env:QT_QPA_PLATFORM = 'windows'
    Invoke-DemoGui '--smoke-test'
    $env:QT_QPA_PLATFORM = 'offscreen'
    Invoke-DemoGui '--smoke-test'
    $tool = "$check\app\vdtool.exe"
    foreach ($task in 'acc','mag','repairMag','gyroCombined','static','repairGyr','repairAcc','gyr24000','basic','detectStatic','detectDynamic','motor') {
        $recording = "$check\app\examples\$task.vdr"
        Invoke-DemoGui "--replay-test app\examples\$task.vdr ui-$task"
        & $tool replay $recording "$check\cli-$task" | Out-Null
        if ($LASTEXITCODE) { throw "Replay failed for $task" }
        $items=@("$task.mask.csv")
        $token=if($task -in 'basic','detectStatic','detectDynamic'){'grade'}else{'params'}
        if ($task -eq 'motor') { $items+=@('motor_1.result.csv','motor_1.metrics.csv','motor.input.csv') }
        else { $items+=@("$($task)_1.$token.csv","$($task)_4.$token.csv") }
        if($token -eq 'grade'){ $items+="$task.feedback.txt" }
        foreach ($item in $items) {
            if ((Get-FileHash "$check\cli-$task\$item").Hash -ne (Get-FileHash "$check\ui-$task\$item").Hash) {
                throw "GUI and CLI differ on $item"
            }
        }
        if (!(Test-Path -LiteralPath "$check\ui-$task\replay.png")) { throw 'No replay screenshot' }
        if ($task -in 'mag','repairMag') {
            & $tool mag-stride $recording "$check\stride-$task" | Out-Null
            if ($LASTEXITCODE) { throw "MAG comparison failed for $task" }
            $expected = if ($task -eq 'mag') { 'different=2664 ' } else { 'different=0 ' }
            if (!(Select-String -LiteralPath "$check\stride-$task\mag-stride.txt" -Quiet -SimpleMatch $expected)) {
                throw "Unexpected selection for $task"
            }
        }
    }
    & $tool export-params "$check\acc.mat" "$check\app\examples\acc.vdr"
    if($LASTEXITCODE){throw 'Package MAT export failed'}
    & $tool convert "$check\app\examples\chunks.mat" "$check\roundtrip.vdr"
    if($LASTEXITCODE){throw 'Package MAT import failed'}
    New-Item -Type Directory -Path "$root\dist" -Force | Out-Null
    Copy-Item -LiteralPath "$check\$name.zip" -Destination $archive
    Copy-Item -LiteralPath "$check\app" -Destination "$root\dist\$name" -Recurse
    "$((Get-FileHash -LiteralPath $archive).Hash)  $name.zip" | Set-Content -Encoding ascii -LiteralPath "$archive.sha256"
    Write-Host "Verified archive: $archive"
    Write-Host "SHA256: $((Get-FileHash -LiteralPath $archive).Hash)"
    Write-Host "Local verification: $check"
} finally {
    foreach ($key in $keys) { [Environment]::SetEnvironmentVariable($key, $saved[$key]) }
}
