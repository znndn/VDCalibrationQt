param([string]$Source="$env:USERPROFILE\Downloads\出厂校准Full+mHand20260717")
# Run locally under the Windows account authorized to use the original tool.
# The profile is not part of the redistributable package.
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Security
$target=Join-Path $env:LOCALAPPDATA 'VirDyn\VDCalibrationQt'
[void](New-Item -ItemType Directory -Path $target -Force)
$wire=[IO.File]::ReadAllText("$Source\VDWAP.m")
$codec=[IO.File]::ReadAllText("$Source\Data_Encrypt.m")
$gui=[IO.File]::ReadAllText("$Source\VDCalibrationTools.m")
$profile=@{}
foreach($type in @('VDSuitFull','mHandPro','DreamsCapX1')){
    $pair=[regex]::Match($codec,"(?m)^elseif [^\r\n]*'$type'[^\r\n]*\r?\n\s*key=\[([\d,]+)\];\s*key2=\[([\d,]+)\];")
    if(!$pair.Success){throw "Unsupported protocol profile $type"}
    $profile[$type]=@($pair.Groups[1].Value.Split(',')+$pair.Groups[2].Value.Split(',')|ForEach-Object{[int]$_})
}
$orders=[regex]::Matches($wire,"'((?:5B 00 00 (?:17|15) FF FF |)80 00 (?:10|12) [0-9A-F ]+(?:5D|7D))'")
foreach($order in $orders){
    $value=$order.Groups[1].Value.Replace(' ','')
    if($value.StartsWith('5B000017')){$profile.full=$value.Substring(18,36)}
    elseif($value.StartsWith('5B000015')){$profile.body=$value.Substring(18,32)}
    elseif($value.StartsWith('800010')){$profile.hand=$value.Substring(6,32)}
}
if(!$profile.full -or !$profile.body -or !$profile.hand){throw 'Unknown handshake'}
$profile.roles=@()
$login=$gui.Substring($gui.IndexOf('function Loginpushbutton_Callback'))
foreach($m in [regex]::Matches($login,"strcmp\(password,\s*'([^']+)'\)")){
    $derive=[Security.Cryptography.Rfc2898DeriveBytes]::new($m.Groups[1].Value,16,180000,[Security.Cryptography.HashAlgorithmName]::SHA256)
    $profile.roles+=@{salt=[Convert]::ToBase64String($derive.Salt);digest=[Convert]::ToBase64String($derive.GetBytes(32))}
    $derive.Dispose()
}
if($profile.roles.Count -ne 3){throw 'Unsupported login policy'}
$payload=[Text.Encoding]::UTF8.GetBytes(($profile|ConvertTo-Json -Depth 5 -Compress))
$sealed=[Security.Cryptography.ProtectedData]::Protect($payload,$null,[Security.Cryptography.DataProtectionScope]::CurrentUser)
[IO.File]::WriteAllBytes("$target\protocol.dat",$sealed)
Write-Host "Provisioned user-local device profile. Keep it on this machine."
