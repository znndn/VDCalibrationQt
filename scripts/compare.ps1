param([string]$Source="$env:USERPROFILE\Downloads\出厂校准Full+mHand20260717",
      [string]$Recording,[string]$Matlab='matlab.exe',[string]$Tool,[string]$Task)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
if(!$Tool){$Tool=Join-Path $root 'build\release\bin\vdtool.exe'}
$qt=if($env:VD_QT_ROOT){$env:VD_QT_ROOT}else{'C:\Qt\6.9.3\msvc2022_64'}
$env:PATH="$qt\bin;$env:PATH"
$dir=Join-Path $root ('local\compare-'+(Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
if($Recording){
    if($Task){& $Tool replay $Recording "$dir\cpp" $Task}
    else{& $Tool replay $Recording "$dir\cpp"}
}else{
    & $Tool example "$dir\cpp"
}
if($LASTEXITCODE){throw "C++ evaluation failed: $LASTEXITCODE"}
$env:VD_LAST_REFERENCE=''
& "$PSScriptRoot\reference.ps1" -Source $Source -Matlab $Matlab -InputDir "$dir\cpp"
if(!$env:VD_LAST_REFERENCE){throw 'No MATLAB result'}
Copy-Item -LiteralPath $env:VD_LAST_REFERENCE -Destination "$dir\matlab" -Recurse
& $Tool compare "$dir\cpp" "$dir\matlab" | Tee-Object -FilePath "$dir\comparison.txt"
if($LASTEXITCODE){throw "Comparison failed. See $dir"}
Write-Host "Verified in $dir"
