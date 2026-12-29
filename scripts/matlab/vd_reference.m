function vd_reference
startup
assert(strcmp(pwd,fileparts(mfilename('fullpath'))))
disp(version)
which Data_Decrypt -all
which Orthogonal -all
which GYRCalibrationFunction -all
assert(startsWith(which('Orthogonal'),[pwd filesep]))
assert(strcmp(which('VDWAP'),fullfile(pwd,'VDWAP.m')))
mkdir results
copyfile('version.csv','results')
diary('results/environment.txt')
ver
diary off
p=getenv('VD_COMPARE_INPUT');
if isempty(p)
    k=(1:200)';
    D=[cos(k).*sin(k/5) sin(k).*sin(k/5) cos(k/5)]*9.8;
    [W,b]=original_fit(D,1);
    assert(norm(W-eye(3))<1e-9 && norm(b)<1e-9)
    disp('Isolated callback extraction OK')
    return
end
for file=dir(fullfile(p,'*.trace.csv'))'
    name=erase(file.name,'.trace.csv');
    if ismember(name,{'acc','mag','repairMag'})
        original_select(p,name)
    end
end
cases=dir(fullfile(p,'*.input.csv'));
assert(~isempty(cases),'No input matrices')
for i=1:numel(cases)
    name=erase(cases(i).name,'.input.csv');
    D=readmatrix(fullfile(p,cases(i).name));
    if strcmp(name,'motor')
        meta=readmatrix(fullfile(p,'motor.meta.csv'));
        circles=readmatrix(fullfile(p,'motor.turns.csv'));
        [s,r,e]=getMotorSpeed(D(:,1:3),D(:,4:5),circles);
        export_matrix(sprintf('motor_%d',meta(3)),'result',[s r e])
    elseif startsWith(name,'acc') || startsWith(name,'mag')
        [W,b,Y,R,ww,bb]=original_fit(D,1+2*startsWith(name,'mag'));
        export_matrix(name,'params',[b' diag(W)' W(1,2:3) W(2,3) R]);
        export_matrix(name,'corrected',Y)
        export_matrix(name,'iterations',[vertcat(ww{:}) reshape([bb{:}],[],1)])
    elseif startsWith(name,'gyr') || startsWith(name,'static')
        speed=strsplit(name,'_');
        seg=find(strcmp(speed{1},{'gyr8000','gyr24000','gyr36000','static'}));
        meta=readmatrix(fullfile(p,[speed{1} '.meta.csv']));
        trace=readmatrix(fullfile(p,[speed{1} '.trace.csv']));
        mask=logical(readmatrix(fullfile(p,[speed{1} '.mask.csv'])));
        c=3+(find(meta(3:end)==str2double(speed{2}))-1)*meta(2);
        time=trace(mask,c+(10:11));time=time-time(1,:);
        args=cell(1,4);args{seg}=D;
        [rate,W,b]=GYRCalibrationFunction(args{:},time,[1:4==seg,seg==4]);
        export_matrix(name,'params',[b diag(W)' W(1,2:3) W(2,3) rate]);
        export_matrix(name,'corrected',D*W+b)
    end
end
end

function original_select(p,name)
global VDWap data_init count_num0 acc_data acc_num mag_data GetDataInit
global mag_sign endtime choose_mode vd_time
meta=readmatrix(fullfile(p,[name '.meta.csv']));
ids=meta(3:end);width=meta(2);
VDWap=struct('frequency',meta(1));count_num0=0;acc_data=[];acc_num=[];
mag_data=[];GetDataInit=[];mag_sign=0;endtime=35;choose_mode=3;
if width==10,choose_mode=5;end
trace=readmatrix(fullfile(p,[name '.trace.csv']));
idx=[find([true;diff(trace(:,1))~=0]);size(trace,1)+1];
mask=zeros(size(trace,1),1);
for i=1:numel(idx)-1
    rows=idx(i):idx(i+1)-1;
    data_init=zeros(numel(rows),(max(ids)+1)*width+1);
    data_init(:,getDataIndex(ids,width,1:width))=trace(rows,4:end);
    vd_time=trace(rows(1),2);
    if strcmp(name,'acc')
        n=size(acc_data,1);
        get_acc([],[],struct(),ids)
        mask(rows)=size(acc_data,1)>n;
        if sum(acc_num>=50)>=24,break,end
    else
        n=size(mag_data,1);
        get_mag([],[],struct(),ids)
        mask(rows)=size(mag_data,1)>n;
        if vd_time>endtime,break,end
    end
end
export_matrix(name,'mask',mask)
end

function export_matrix(name,kind,M)
assert(all(isfinite(M(:))) && isreal(M))
dlmwrite(fullfile('results',[name '.' kind '.csv']),M,'precision','%.17g');
end
