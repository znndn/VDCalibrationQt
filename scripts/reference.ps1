param([string]$Source="$env:USERPROFILE\Downloads\出厂校准Full+mHand20260717",
      [string]$InputDir, [string]$Matlab='matlab.exe', [switch]$PrepareOnly,
      [string]$ConfirmedFullPort, [int]$Node=-1, [ValidateSet("probe","acc","static","mag","motor")][string]$Capture="probe",
      [ValidateSet(8000,24000,36000)][int]$Speed=36000,[int]$Circles=10,[int]$MotorId=0,
      [string]$VdwapFile,[string[]]$FullStream)
$ErrorActionPreference='Stop'
if ($FullStream -and ($ConfirmedFullPort -or $InputDir -or $PrepareOnly)) {
    throw 'FullStream is a separate offline check'
}
if ($VdwapFile) {
    if ($ConfirmedFullPort) { throw 'VDWAP override is for isolated offline verification only' }
    $VdwapFile=(Resolve-Path -LiteralPath $VdwapFile).Path
    if ([IO.Path]::GetFileName($VdwapFile) -ne 'VDWAP.m') { throw 'Expected VDWAP.m' }
}
$root=Split-Path $PSScriptRoot -Parent
$Source=(Resolve-Path -LiteralPath $Source).Path
$work=Join-Path $root ('build\matlab\' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path "$work\FunctionBase" | Out-Null
if ($InputDir) { $inputPath=(Resolve-Path -LiteralPath $InputDir).Path }
# No GUI startup, serial binding, original datasets, passwords or original save paths in these scripts.
$files=@('VDWAP','Data_Encrypt','Data_Decrypt','DetectorMultFace','getDataIndex',
'GYRCalibrationFunction','GYRCalibrationFunctionWithSpeed','GYRCalibrationError','getMotorSpeed',
'FindNode','loadSaveAllData','FunctionBase/Orthogonal','FunctionBase/module','FunctionBase/mat_T',
'FunctionBase/w_matrix','FunctionBase/AttitudeAngle','FunctionBase/AcosAngle','FunctionBase/GB')
$utf8=New-Object System.Text.UTF8Encoding($false,$true)
$package=Join-Path $Source 'VDCalibrationTools.mlappinstall'
$sourceFiles=@("$Source\VDCalibrationTools.m","$Source\VDCalibrationTools.fig")
if(Test-Path -LiteralPath $package){
    $sourceFiles+=$package
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $zip=[IO.Compression.ZipFile]::OpenRead($package)
    try{
        foreach($file in $files){
            if($file.StartsWith('FunctionBase/')){
                $entry=$zip.GetEntry("fsroot/$file.m")
                if(!$entry){throw "Required bundled dependency missing: $file"}
                [IO.Compression.ZipFileExtensions]::ExtractToFile($entry,"$work\$file.m")
            }
        }
    }finally{$zip.Dispose()}
}
[IO.File]::WriteAllText("$work\startup.m","projectRoot=fileparts(mfilename('fullpath'));cd(projectRoot);addpath(fullfile(projectRoot,'FunctionBase'),'-begin');addpath(projectRoot,'-begin');",$utf8)
foreach ($file in $files) {
    $src=Join-Path $Source "$file.m"
    if ($file -eq 'VDWAP' -and $VdwapFile) { $src=$VdwapFile }
    if($file.StartsWith("FunctionBase/") -and (Test-Path -LiteralPath $package)){$src="$work\$file.m"}
    $sourceFiles+=$src
    try { $code=[IO.File]::ReadAllText($src,$utf8) }
    catch { $code=[IO.File]::ReadAllText($src,[Text.Encoding]::GetEncoding(936)) }
    [IO.File]::WriteAllText("$work\$file.m",$code,$utf8)
}
$sourceText=[IO.File]::ReadAllText("$Source\VDCalibrationTools.m",$utf8)
function Get-OriginalBlock([string]$StartText,[string]$EndText,[string]$Text=$sourceText) {
    $i=$Text.IndexOf($StartText,[StringComparison]::Ordinal)
    if ($i -lt 0) {throw "Reference start missing: $StartText"}
    $j=$Text.IndexOf($EndText,$i+1,[StringComparison]::Ordinal)
    if ($j -le $i) {throw "Reference end missing: $EndText"}
    return $Text.Substring($i,$j-$i)
}
$math=Get-OriginalBlock 'Data=acc_data(:,Node_need(zz)*15+(1:3));' 'M{zz}=Data;'
$math='if jiaozhun_mode==1'+"`n"+$math+(Get-OriginalBlock 'M{zz}=Data;' 'look_w=[look_w,abs(')
$prefix="function [mw,mb,Mout,Md,ww,bb]=original_fit(Data,jiaozhun_mode)`nNode_need=0;zz=1;acc_data=Data;mag_data=[zeros(size(Data,1),6) Data];`n"
[IO.File]::WriteAllText("$work\original_fit.m",$prefix+$math+"`nMout=Mout{1};`n",$utf8)
$still=Get-OriginalBlock 'function still=is_still_15' 'function still=is_still('
[IO.File]::WriteAllText("$work\is_still_15.m",$still,$utf8)
# Keep the selection code of the GUIDE callbacks. Replace only the drawing, clock,
# audible notification and stop callback (which normally saves CalibrationParam.mat).
$acc=Get-OriginalBlock 'function get_acc(' 'function get_gyrWithSpeed('
$acc=$acc -replace '(?s)axes\(handles.axes2\);.*?drawnow;','h_acc=[];'
$acc=$acc -replace 'VDWap.HubRing\(\d\);','' -replace 'stop_data_button_Callback\(.*?\);',''
$acc=$acc -replace 'handles.info_text.String=','vd_hint=' -replace 'global h_acc','global vd_hint h_acc'
[IO.File]::WriteAllText("$work\get_acc.m",$acc,$utf8)
$still10=Get-OriginalBlock 'function still=is_still(' 'function get_acc('
[IO.File]::WriteAllText("$work\is_still.m",$still10,$utf8)
foreach($name in @('get_gyrWithSpeed','get_gyrWithStill')){
    $next=if($name -eq 'get_gyrWithSpeed'){'get_gyrWithStill'}else{'get_gyrWithMotor'}
    $gyr=Get-OriginalBlock "function $name(" "function $next("
    $gyr=$gyr -replace 'VDWap.HubRing\(\d\);','' -replace '(?m)^\s*set\(\s*h_gyr.*$','' -replace 'drawnow;',''
    [IO.File]::WriteAllText("$work\$name.m",$gyr,$utf8)
}
$magFix=Get-OriginalBlock 'data=mag_data(:,Node_need(ii)*10+(7:9));' 'cangood=1;'
$accFix=Get-OriginalBlock 'data=acc_data(:,Node_need(ii)*10+(1:3));' 'cangood=1;'
$repair="function [b,Y,sd]=original_repair(D,mag)`nii=1;Node_need=0;`nif mag`nmag_data=[zeros(size(D,1),6) D];`n"+$magFix+"`nb=MO;Y=Mout{ii};`nelse`nacc_data=D;`n"+$accFix+"`nb=AO;Y=data_out;`nend`nsd=std_back;`nend"
[IO.File]::WriteAllText("$work\original_repair.m",$repair,$utf8)
# Keep the six-face detector's initialization, window and decision branches.
# Replace the serial read loop with recorded batches; exclude plot and device calls.
$callback=Get-OriginalBlock 'function ACCRepairButton_Callback(' 'data=acc_data(:,Node_need(ii)*10+(1:3));'
$init=Get-OriginalBlock 'GetDataInit=[];' 'count_num0all = 100;' $callback
$step=Get-OriginalBlock 'n=size(data_init,1);' 'GetDataInit(1:end-len,:)=[];' $callback
$step=$step -replace '(?m)^[ \t]*(title\(|handles\.info_text\.String=|VDWap\.HubRing\(|drawnow;).*$', ''
if($step -match 'VDWap\.|\b(figure|fopen|save|plot)\b'){throw 'Unexpected I/O in repair selector'}
$selector=@"
function mask=original_repair_select(trace,idx,Node_need)
$init
count_num0all = 100;
h_acc=[];stop_sign=0;acc_data=[];
mask=zeros(size(trace,1),1);
for batch=1:numel(idx)-1
    rows=idx(batch):idx(batch+1)-1;
    data_init=zeros(numel(rows),(max(Node_need)+1)*10+1);
    data_init(:,getDataIndex(Node_need,10,1:10))=trace(rows,4:end);
    previous=size(acc_data,1);
    $step
    GetDataInit(1:end-len,:)=[];
    mask(rows)=size(acc_data,1)>previous;
    if stop_sign,break,end
end
end
"@
[IO.File]::WriteAllText("$work\original_repair_select.m",$selector,$utf8)
# Extract only numeric branches from the three GUIDE diagnostics. DataStatus==1
# is represented by a nonempty trace batch. No instrument, timer or figure is used.
$basic=Get-OriginalBlock 'odata_acc_bad=[];' 'bad_senor=union('
$static=Get-OriginalBlock 'function StatusPropertyButton_Callback(' 'function DynamicPropertyButton_Callback('
$dynamic=Get-OriginalBlock 'function DynamicPropertyButton_Callback(' 'function radiobutton2_Callback('
$statInit=Get-OriginalBlock 'GetDataInit=[];' 'f1=figure;' $static
$statStep=Get-OriginalBlock 'NodeNum_get=length(Node);' 'GetDataInit(1:end-len,:)=[];' $static
$statStep=$statStep -replace '(?m)^[ \t]*(title\(|handles\.info_text\.String=|VDWap\.HubRing\(|drawnow;).*$', ''
$dynStep=Get-OriginalBlock 'nd=size(data,1);' 'if ~isempty(data_init)' $dynamic
$statGrade=Get-OriginalBlock 'jdata_acc_bad=[];' 'for ii=VDWap.NodesAll' $static
$dynGrade=Get-OriginalBlock 'jdata_mag_bad=[];' 'if isempty(jdata_mag_bad)' $dynamic
foreach ($part in @($basic,$statInit,$statStep,$dynStep,$statGrade,$dynGrade)) {
    if ($part -match 'VDWap\.(?!w_s\b)|\b(figure|fopen|save|plot|drawnow|handles|system|serialport)\b'){
        throw 'Unexpected I/O in diagnostic callback'
    }
}
$detect=@"
function [mask,grades,indicators]=original_diagnose(name,trace,ids)
idx=[find([true;diff(trace(:,1))~=0]);size(trace,1)+1];
mask=zeros(size(trace,1),1);
raw=zeros(size(trace,1),(max(ids)+1)*10+1);
raw(:,getDataIndex(ids,10,1:10))=trace(:,4:end);
Node=ids; Node_get=[]; data_init=[]; stop_sign=0; h_acc=[];
$statInit
if strcmp(name,'detectDynamic'),len=10;end
for batch=1:numel(idx)-1
    rows=idx(batch):idx(batch+1)-1;
    data=raw(rows,:); before=size(data_init,1);
    if strcmp(name,'basic')
        data_init=[data_init;data]; stop_sign=batch==120;
    elseif strcmp(name,'detectStatic')
        $statStep
        GetDataInit(1:end-len,:)=[];
    else
        if trace(rows(1),2)<=5,continue,end
        $dynStep
        stop_sign=trace(rows(1),2)>=15;
    end
    mask(rows)=size(data_init,1)>before;
    if stop_sign,break,end
end
assert(isequal(raw(logical(mask),:),data_init))
grades=-ones(numel(ids),3); indicators=cell(numel(ids),1);
VDWap=struct('w_s',.07*pi/180);
rng(0,'twister')
for index=1:numel(ids)
    id=ids(index); Node=id; Node_get=id;
    if strcmp(name,'basic')
        $basic
        grades(index,:)=2*[~isempty(odata_acc_bad) ~isempty(odata_gyr_bad) ~isempty(odata_mag_bad)];
        d=[df_acc df_gyr df_mag];
        indicators{index}=[sum(d==0);sum(abs(d)>20000)];
    elseif strcmp(name,'detectStatic')
        $statGrade
        grades(index,1)=~isempty(jdata_acc_bad)+2*~isempty(jdata_acc_awful);
        grades(index,2)=~isempty(jdata_gyr_bad)+2*~isempty(jdata_gyr_awful);
        indicators{index}=[sum(mo_acc>.2) sum(mo_acc>.4) gb_gyr];
    else
        $dynGrade
        grades(index,3)=~isempty(jdata_mag_bad)+2*~isempty(jdata_mag_awful);
        indicators{index}=[MO{id+1}' std_mag std(d2)];
    end
end
end
"@
[IO.File]::WriteAllText("$work\original_diagnose.m",$detect,$utf8)
$cc=Get-OriginalBlock 'function cc_bad_mini(' 'function startDetectButton_Callback('
$checks=Get-OriginalBlock 'for zz=useNode' 'VDWap.Close();' $cc
$checks=$checks.Replace('[CalibrationParam,CalibrationStatus]=VDWap.ReadCalibrationRaw(zz);','CalibrationStatus=1;')
if($checks -match 'VDWap\.(?!NodesRightHand|NodesLeftHand)|\b(figure|save|system|serialport|fopen)\b'){
    throw 'Unexpected I/O in parameter check'
}
$grade=@"
function bad=original_parameter_check(raw)
VDWap=struct('NodesRightHand',5,'NodesLeftHand',8);
bad=zeros(size(raw,1),3);
for k=1:size(raw,1)
    useNode=1+4*raw(k,1); Node=useNode;
    CalibrationParam=repmat(raw(k,2:end),1,3);
    acc_bad=[];gyr_bad=[];mag_bad=[];
    $checks
    bad(k,:)=[~isempty(acc_bad),~isempty(gyr_bad),~isempty(mag_bad)];
end
end
"@
[IO.File]::WriteAllText("$work\original_parameter_check.m",$grade,$utf8)
# Recover old-GYR compensation and plotting statistics without reading a device.
$motorStop=Get-OriginalBlock 'function MotorStopButton_Callback(' 'function MotorIDEdit_Callback('
$apply=Get-OriginalBlock 'if CalibrationStatus==1' 'VDWap.Close();' $motorStop
$stats=Get-OriginalBlock 'n=size(GyrList,1);' 'figure;' $motorStop
if (($apply+$stats) -match 'VDWap\.|\b(figure|fopen|save|plot|handles|system|serialport)\b'){
    throw 'Unexpected I/O in motor callback'
}
$inputMotor=@"
function [D,av,sd]=original_motor_input(raw,old)
GyrList=raw(:,4:6);
CalibrationStatus=numel(old)==9;
CalibrationParam=[zeros(1,9) reshape(old,1,[])];
$apply
$stats
D=[GyrList raw(:,10:11)];
av=gyrL_mo_mean; sd=gyrL_mo_std;
end
"@
[IO.File]::WriteAllText("$work\original_motor_input.m",$inputMotor,$utf8)
$motor=[IO.File]::ReadAllText("$work\getMotorSpeed.m",$utf8)
$diagnostic=$motor.Replace('[Speed, RateGYR, err]=getMotorSpeed(', '[Speed, RateGYR, err,time_rate,ErrGYR,start_num,end_num]=original_motor(')
if($diagnostic -eq $motor){throw 'Motor reference signature changed'}
[IO.File]::WriteAllText("$work\original_motor.m",$diagnostic,$utf8)
# Expose the existing iteration variables in isolated copies of the two GYR solvers.
foreach($name in @('GYRCalibrationFunction','GYRCalibrationFunctionWithSpeed')){
    $text=[IO.File]::ReadAllText("$work\$name.m",$utf8)
    $detail=$text.Replace("[time_rate,w,b,str]=$name(", "[time_rate,w,b,str,ww,bb]=original_$name(")
    if($detail -eq $text){throw "GYR reference signature changed: $name"}
    $detail=$detail -replace '(?m)^w=eye\(3\);','ww={};bb={};w=eye(3);'
    [IO.File]::WriteAllText("$work\original_$name.m",$detail,$utf8)
}
$mag=Get-OriginalBlock 'function get_mag(' 'function FirstCalibration_Callback('
$mag=$mag -replace 't=toc;','global vd_time; t=vd_time;' -replace 'VDWap.HubRing\(\d\);','' -replace 'stop_data_button_Callback\(.*?\);',''
$mag=$mag -replace 'handles.info_text.String=','vd_hint=' -replace 'set\(h_mag,.*',''
[IO.File]::WriteAllText("$work\get_mag.m",$mag,$utf8)
if(!$ConfirmedFullPort){
    # Exercise the six original numeric readers in isolation. Their only inputs
    # are byte vectors and a supplied host time, never a port.
    $wireText=[IO.File]::ReadAllText("$work\VDWAP.m",$utf8)
    foreach($device in 'VDSuitFull','mHandPro','X1'){
        foreach($format in 'BeforeAndAfter','QuatRawTims'){
            $fn="ReadData$format$device"
            $pattern='(?ms)^        function \[data_init,Node,DataStatus\]='+$fn+'\(\w+\).*?^        end\b'
            $original=[regex]::Match($wireText,$pattern).Value
            if(!$original){throw "Original stream reader missing: $fn"}
            $isolated=$original.Replace("$fn(self)","original_$fn(self,rawBlock,host)")
            $isolated=$isolated.Replace('self.getBytesAvailable()','numel(rawBlock)').Replace('self.getInputBufferSize()','Inf')
            $isolated=$isolated.Replace('self.Read(s_num)','rawBlock')
            $isolated=$isolated -replace 'java\.lang\.System\.nanoTime\(\)\s*/\s*1e9\s*-\s*self\.ComputerTimeStart','host'
            if($isolated -match 'self\.(Read|Write|Open|Close|getBytesAvailable|getInputBufferSize)|nanoTime|serialport|fopen' -or
               !$isolated.Contains('self.Temp_b;rawBlock') -or !$isolated.Contains("original_$fn(")){
                throw "Reader still depends on external I/O: $fn"
            }
            [IO.File]::WriteAllText("$work\original_$fn.m",$isolated,$utf8)
        }
    }
}
Copy-Item -Path "$PSScriptRoot\matlab\*.m" -Destination $work
Get-FileHash -LiteralPath $sourceFiles |
    Select-Object @{Name='File';Expression={Split-Path $_.Path -Leaf}},Hash |
    Export-Csv -Path "$work\version.csv"
Write-Host "Isolated reference: $work"
if($PrepareOnly){return}
$entry="vd_reference"
if ($FullStream) {
    $paths = foreach ($path in $FullStream) {
        if ([IO.Path]::GetExtension($path) -ne '.vdr') { throw 'Expected native VDR files' }
        (Resolve-Path -LiteralPath $path).Path
    }
    [IO.File]::WriteAllLines("$work\full-stream.txt",[string[]]$paths,$utf8)
    $entry = 'vd_check_full'
}
if ($ConfirmedFullPort) {
    if ($ConfirmedFullPort -notmatch '^COM[0-9]+$' -or $Node -gt 16 -or ($Capture -ne "probe" -and $Node -lt 0)){throw 'Check target port and node'}
    $env:VD_CONFIRMED_PORT=$ConfirmedFullPort
    $env:VD_NODE=[string]$Node
    $env:VD_TASK=$Capture
    $env:VD_SPEED=[string]$Speed
    $env:VD_CIRCLES=[string]$Circles
    $env:VD_MOTOR=[string]$MotorId
    $env:VD_OUT=Join-Path $root ('local\' + $Capture+'-'+(Get-Date -Format yyyyMMdd-HHmmss))
    New-Item -ItemType Directory -Path $env:VD_OUT | Out-Null
    $wire=[IO.File]::ReadAllText("$work\VDWAP.m",$utf8)
    $wire=$wire.Replace("fwrite(self.COMMoudle, str2, 'uint8', 'sync');","vd_wire('tx',str2);fwrite(self.COMMoudle, str2, 'uint8', 'sync');")
    $wire=$wire.Replace("b=fread(self.COMMoudle,self.COMMoudle.BytesAvailable);","b=fread(self.COMMoudle,self.COMMoudle.BytesAvailable);vd_wire('rx',b);")
    $wire=$wire.Replace("b=fread(self.COMMoudle,number);","b=fread(self.COMMoudle,number);vd_wire('rx',b);")
    [IO.File]::WriteAllText("$work\VDWAP.m",$wire,$utf8)
    $entry='vd_capture'
    Write-Host "Local recording: $env:VD_OUT"
    if($Capture -eq 'acc'){
        Start-Process -FilePath (Get-Process -Id $PID).Path -WindowStyle Normal -ArgumentList @('-NoProfile','-File',('"' + $PSScriptRoot + '\progress.ps1"'),('"' + $env:VD_OUT + '"'))
    }
}
$env:VD_COMPARE_INPUT=$inputPath
$process=Start-Process -FilePath $Matlab -WorkingDirectory $work -WindowStyle Hidden -Wait -PassThru -ArgumentList @('-wait','-sd',('"' + $work + '"'),'-logfile','reference.log','-batch',$entry)
if($ConfirmedFullPort){New-Item -ItemType File -Path "$env:VD_OUT\ended" -Force | Out-Null}
Get-Content -LiteralPath "$work\reference.log" -Encoding UTF8 -Tail 18
if($process.ExitCode -ne 0){ throw "MATLAB exit $($process.ExitCode). See $work\reference.log" }
if($InputDir){
    $env:VD_LAST_REFERENCE="$work\results"
    Write-Host "Reference outputs: $work\results"
}
