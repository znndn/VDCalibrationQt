param([string]$Source="$env:USERPROFILE\Downloads\出厂校准Full+mHand20260717",
      [string]$Recording,[string]$Matlab='matlab.exe',[string]$Tool,[string]$Task,
      [switch]$MagStride,[switch]$GyrSelection,[int[]]$WindowSeconds,[string]$VdwapFile,
      [string[]]$FullStartup,[string[]]$FullClock,[string[]]$MotorRuns,[switch]$NoTime)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
if(!$Tool){$Tool=Join-Path $root 'build\release\bin\vdtool.exe'}
$qt=if($env:VD_QT_ROOT){$env:VD_QT_ROOT}else{'C:\Qt\6.9.3\msvc2022_64'}
$env:PATH="$qt\bin;$env:PATH"
$dir=Join-Path $root ('local\compare-'+(Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
$diagnosticOnly=$false
if($WindowSeconds -and (!$GyrSelection -or $WindowSeconds.Count -ne 2)){
    throw 'WindowSeconds only supports -GyrSelection with a start,end pair in seconds'
}
if ($FullClock -and ($FullStartup -or $NoTime)) { throw 'FullClock requires a separate timed comparison' }
$fullAudit = $FullStartup -or $FullClock
if (($MotorRuns -or $NoTime) -and !$fullAudit) { throw 'These options require -FullStartup or -FullClock' }
if ($fullAudit) {
    if ($Recording -or $MagStride -or $GyrSelection -or $Task -or $WindowSeconds) {
        throw 'Full diagnostics cannot be combined with a single recording'
    }
    $action = 'audit-full-start'
    $segments = $FullStartup
    if ($FullClock) {
        $action = 'audit-full-clock'
        $segments = $FullClock
    }
    $opts = @()
    if (!$NoTime) { $opts += '--time' }
    if ($MotorRuns -and $MotorRuns.Count -ne 3) { throw 'Expected three motor recordings' }
    foreach ($record in $MotorRuns) { $opts += @('--motor-run', $record) }
    & $Tool $action "$dir\cpp" @opts @segments
    if ($LASTEXITCODE -ne 2 -or !(Test-Path -LiteralPath "$dir\cpp\gyroCombined.parts.csv") -or
        (Test-Path -LiteralPath "$dir\cpp\gyroCombined.vdr")) {
        throw 'Expected only a Full diagnostic report'
    }
    $diagnosticOnly = $true
}elseif($GyrSelection){
    if($MagStride -or !$Recording -or $Task -notin 'gyr8000','gyr24000','gyr36000'){
        throw 'Specify -GyrSelection -Recording FILE -Task gyr8000|gyr24000|gyr36000'
    }
    & $Tool gyr-selection $Recording "$dir\cpp" $Task @WindowSeconds
    $diagnosticOnly=$LASTEXITCODE -eq 2
    if($LASTEXITCODE -notin @(0,2)){throw 'GYR selection failed'}
}elseif($MagStride){
    if(!$Recording -or $Task){throw 'Use -MagStride with a factory QuaRawTime MAG recording only'}
    & $Tool mag-stride $Recording "$dir\cpp"
    $diagnosticOnly=$LASTEXITCODE -eq 2
    if($LASTEXITCODE -notin @(0,2) -or !(Test-Path -LiteralPath "$dir\cpp\mag.trace.csv")){
        throw 'Factory MAG diagnosis requires a 15-column QuaRawTime recording'
    }
}elseif($Recording){
    if($Task){& $Tool replay $Recording "$dir\cpp" $Task}
    else{& $Tool replay $Recording "$dir\cpp"}
}else{
    & $Tool example "$dir\cpp"
}
if($LASTEXITCODE -and !$diagnosticOnly){throw "C++ evaluation failed: $LASTEXITCODE"}
$env:VD_LAST_REFERENCE=''
& "$PSScriptRoot\reference.ps1" -Source $Source -Matlab $Matlab -InputDir "$dir\cpp" -VdwapFile $VdwapFile
if(!$env:VD_LAST_REFERENCE){throw 'No MATLAB result'}
Copy-Item -LiteralPath $env:VD_LAST_REFERENCE -Destination "$dir\matlab" -Recurse
& $Tool compare "$dir\cpp" "$dir\matlab" | Tee-Object -FilePath "$dir\comparison.txt"
if($LASTEXITCODE){throw "Comparison failed. See $dir"}
if(!$Recording -and !$fullAudit){
    # MATLAB -> Qt -> MATLAB. Let the original chunk loader and MATLAB's own
    # type system validate both compressed and uncompressed synthetic files.
    $round=Join-Path $dir 'roundtrip'
    New-Item -ItemType Directory -Path $round | Out-Null
    function Invoke-OfflineTool {
        & $Tool @args
        if($LASTEXITCODE){throw "MAT conversion failed: $LASTEXITCODE ($dir)"}
    }
    Invoke-OfflineTool params "$dir\matlab\params-v7.mat" "$round\params-qt.mat"
    Invoke-OfflineTool export-params "$round\combined.mat" --base "$dir\matlab\params-v7.mat" "$dir\cpp\acc.vdr" "$dir\cpp\gyroCombined.vdr" "$dir\cpp\mag.vdr"
    Invoke-OfflineTool convert "$dir\matlab\chunks-v7.mat" "$round\v7.vdr"
    Invoke-OfflineTool convert "$dir\matlab\chunks-v6.mat" 2 100 qua "$round\v6.vdr"
    foreach ($version in @("v6","v7")){
        Invoke-OfflineTool export-recording "$round\$version.vdr" "$round\$version-qt.mat"
    }
    Invoke-OfflineTool export-recording "$dir\cpp\repairAcc.vdr" "$round\repairAcc.mat"
    Invoke-OfflineTool convert "$round\repairAcc.mat" "$round\repairAcc.vdr"
    Invoke-OfflineTool replay "$round\repairAcc.vdr" "$round\repair" | Out-Null
    foreach($file in Get-ChildItem -LiteralPath "$round\repair" -Filter '*.csv'){
        if((Get-FileHash -LiteralPath $file.FullName).Hash -ne
           (Get-FileHash -LiteralPath (Join-Path "$dir\cpp" $file.Name)).Hash){
            throw "10-column recording changed: $($file.Name)"
        }
    }
    $work=Split-Path -Parent $env:VD_LAST_REFERENCE
    $env:VD_ROUNDTRIP=$round
    $process=Start-Process -FilePath $Matlab -WorkingDirectory $work -WindowStyle Hidden -Wait -PassThru -ArgumentList @('-wait','-sd',('"' + $work + '"'),'-logfile','mat-check.log','-batch','vd_verify_mat')
    Get-Content -LiteralPath "$work\mat-check.log" -Encoding UTF8 -Tail 12
    if($process.ExitCode -ne 0){throw "MAT round-trip failed ($work\mat-check.log)"}
    Copy-Item -LiteralPath "$work\mat-check.log" -Destination $round
}
Write-Host "Verified in $dir"
if($diagnosticOnly){Write-Warning 'Diagnostic comparison only. Capture or fits rejected. Do not apply.'}
