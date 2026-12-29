param([string]$Source='D:\WorkSpace\CalibrateFull+mHand20260717',
      [string]$InputDir, [string]$Matlab='matlab.exe', [switch]$PrepareOnly)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$Source=(Resolve-Path -LiteralPath $Source).Path
$work=Join-Path $root ('build\matlab\' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path "$work\FunctionBase" | Out-Null
if ($InputDir) { $inputPath=(Resolve-Path -LiteralPath $InputDir).Path }
# No GUI startup, serial binding, original datasets, passwords or original save paths in these scripts.
$files=@('startup','VDWAP','Data_Encrypt','Data_Decrypt','DetectorMultFace','getDataIndex',
'GYRCalibrationFunction','GYRCalibrationFunctionWithSpeed','GYRCalibrationError','getMotorSpeed',
'FindNode','loadSaveAllData','FunctionBase/Orthogonal','FunctionBase/module','FunctionBase/mat_T',
'FunctionBase/w_matrix','FunctionBase/AttitudeAngle','FunctionBase/AcosAngle')
$utf8=New-Object System.Text.UTF8Encoding($false,$true)
foreach ($file in $files) {
    $src=Join-Path $Source "$file.m"
    try { $code=[IO.File]::ReadAllText($src,$utf8) }
    catch { $code=[IO.File]::ReadAllText($src,[Text.Encoding]::GetEncoding(936)) }
    [IO.File]::WriteAllText("$work\$file.m",$code,$utf8)
}
$sourceText=[IO.File]::ReadAllText("$Source\VDCalibrationTools.m",$utf8)
function Get-OriginalBlock([string]$StartText,[string]$EndText) {
    $i=$sourceText.IndexOf($StartText,[StringComparison]::Ordinal)
    if ($i -lt 0) {throw "Reference start missing: $StartText"}
    $j=$sourceText.IndexOf($EndText,$i+1,[StringComparison]::Ordinal)
    if ($j -le $i) {throw "Reference end missing: $EndText"}
    return $sourceText.Substring($i,$j-$i)
}
$math=Get-OriginalBlock 'Data=acc_data(:,Node_need(zz)*15+(1:3));' 'M{zz}=Data;'
$math='if jiaozhun_mode==1'+"`n"+$math+(Get-OriginalBlock 'M{zz}=Data;' 'look_w=[look_w,abs(')
$prefix="function [mw,mb,Mout,Md,ww,bb]=original_fit(Data,jiaozhun_mode)`nNode_need=0;zz=1;acc_data=Data;mag_data=[zeros(size(Data,1),6) Data];`n"
[IO.File]::WriteAllText("$work\original_fit.m",$prefix+$math+"`nMout=Mout{1};`n",$utf8)
$still=Get-OriginalBlock 'function still=is_still_15' 'function still=is_still('
[IO.File]::WriteAllText("$work\is_still_15.m",$still,$utf8)
Copy-Item -Path "$PSScriptRoot\matlab\*.m" -Destination $work
Get-FileHash -LiteralPath (@('VDCalibrationTools')+$files | ForEach-Object { "$Source\$_.m" }) |
    Select-Object @{Name='File';Expression={Split-Path $_.Path -Leaf}},Hash |
    Export-Csv -Path "$work\version.csv" -NoTypeInformation
Write-Host "Isolated reference: $work"
if($PrepareOnly){return}
$env:VD_COMPARE_INPUT=$inputPath
$process=Start-Process -FilePath $Matlab -WorkingDirectory $work -WindowStyle Hidden -Wait -PassThru -ArgumentList @('-wait','-sd',('"' + $work + '"'),'-logfile','reference.log','-batch','vd_reference')
Get-Content -LiteralPath "$work\reference.log" -Encoding UTF8 -Tail 40
if($process.ExitCode -ne 0){ throw "MATLAB exit $($process.ExitCode). See $work\reference.log" }
if($InputDir){Write-Host "Reference outputs: $work\results"}
