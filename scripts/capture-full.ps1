# 人工确认后独立启动。仅发握手、读备份和采集控制，不执行修复下发。
param([Parameter(Mandatory=$true)][ValidatePattern('^COM[0-9]+$')][string]$ConfirmedFullPort,
      [Parameter(Mandatory=$true)][ValidateSet('MagPair','MagOnly','SixFaces','Gyr24000')][string]$Task)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$tool=Join-Path $root 'build\release\bin\vdrecord.exe'
if(!(Test-Path -LiteralPath $tool)){throw 'Build the regular Release configuration first'}
$port=Get-CimInstance Win32_SerialPort | Where-Object {
    $_.DeviceID -eq $ConfirmedFullPort -and $_.PNPDeviceID -like 'USB\VID_04E2&PID_1410*'
}
if(!$port){throw 'Expected the confirmed XR21V1410 port'}
$six=$Task -eq 'SixFaces'
$gyr=$Task -eq 'Gyr24000'
$prefix=if($six){'six'}elseif($gyr){'gyr'}else{'mag'}
$out=Join-Path $root ("local\$prefix-"+(Get-Date -Format yyyyMMdd-HHmmss-fff))
if(Test-Path -LiteralPath $out){throw 'Output directory already exists'}
$flag=if($six){'--six-faces'}elseif($gyr){'--gyr-24000'}elseif($Task -eq 'MagOnly'){'--mag-only'}else{'--mag-pair'}
$promptFlag=if($six){'-Six'}elseif($gyr){'-Gyr'}else{'-Mag'}
Write-Host "Recording to $out"
$display=Start-Process -FilePath (Get-Process -Id $PID).Path -WindowStyle Normal -PassThru -ArgumentList @('-NoProfile','-File',('"' + $PSScriptRoot + '\progress.ps1"'),('"' + $out + '"'),$promptFlag)
try{
    & $tool --confirmed-full $ConfirmedFullPort --new-directory $out $flag
    if($LASTEXITCODE){throw "Recording stopped. Keep the files in $out"}
    New-Item -ItemType File -Path "$out\complete" | Out-Null
}finally{
    if(Test-Path -LiteralPath $out){New-Item -ItemType File -Path "$out\ended" | Out-Null}
    elseif(!$display.HasExited){[void]$display.CloseMainWindow()}
    $display.Dispose()
}
