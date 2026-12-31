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
fid=fopen('results/environment.txt','w');
for dependency=ver
    fprintf(fid,'%s %s %s\n',dependency.Name,dependency.Version,dependency.Release);
end
fclose(fid);
p=getenv('VD_COMPARE_INPUT');
if isempty(p)
    k=(1:200)';
    D=[cos(k).*sin(k/5) sin(k).*sin(k/5) cos(k/5)]*9.8;
    [W,b]=original_fit(D,1);
    assert(norm(W-eye(3))<1e-9 && norm(b)<1e-9)
    disp('Isolated callback extraction OK')
    return
end
% Keep a rejected field fit reproducible. Original Orthogonal can return a
% complex matrix. Never feed the real part of that matrix into a calibration.
if isfile(fullfile(p,'masks.csv')) && isfile(fullfile(p,'mag.trace.csv'))
    trace=readmatrix(fullfile(p,'mag.trace.csv'));
    meta=readmatrix(fullfile(p,'mag.meta.csv'));
    masks=readmatrix(fullfile(p,'masks.csv'),'NumHeaderLines',1);
    assert(meta(2)==15 && size(masks,1)==size(trace,1))
    for method=1:2
        names={'mag','magLayout'}; name=names{method};
        mask=original_select(p,name,meta,trace);
        assert(isequal(mask,masks(:,method+3)),'MAG selector mismatch')
        export_matrix(name,'mask',mask)
        for k=3:numel(meta)
            D=trace(logical(mask),3+(k-3)*15+(7:9));
            [W,b,Y,R,ww,bb]=original_fit(D,3);
            invalid=find(cellfun(@(m) ~isreal(m)||any(~isfinite(m(:))),ww),1);
            if isempty(invalid),invalid=0;end
            fprintf('%s id=%d selected=%d invalidIteration=%d resultReal=%d\n',...
                name,meta(k),nnz(mask),invalid,isreal(W)&&isreal(b)&&isreal(Y));
            prefix=sprintf('%s_%d',name,meta(k));
            export_matrix(prefix,'invalidIteration',invalid)
            if ~invalid
                export_matrix(prefix,'params',[b' diag(W)' W(1,2:3) W(2,3) R])
                export_matrix(prefix,'corrected',Y)
            end
        end
    end
    return
end
for file=dir(fullfile(p,'*.trace.csv'))'
    name=erase(file.name,'.trace.csv');
    if ismember(name,{'basic','detectStatic','detectDynamic'})
        meta=readmatrix(fullfile(p,[name '.meta.csv']));
        trace=readmatrix(fullfile(p,file.name));
        assert(meta(2)==10)
        [mask,grades,metrics]=original_diagnose(name,trace,meta(3:end));
        export_matrix(name,'mask',mask)
        for k=3:numel(meta)
            node=sprintf('%s_%d',name,meta(k));
            export_matrix(node,'grade',grades(k-2,:))
            export_matrix(node,'metrics',metrics{k-2})
        end
    end
    if strcmp(name,'angle')
        meta=readmatrix(fullfile(p,'angle.meta.csv'));
        data=readmatrix(fullfile(p,'angle.trace.csv'));
        export_matrix(name,'mask',ones(size(data,1),1))
        for k=3:numel(meta)
            cols=3+(k-3)*15+(12:15);
            q=GYRCalibrationError(data(10,cols),data(end-10,cols));
            export_matrix(sprintf('angle_%d',meta(k)),'result',q);
        end
    end
    if ismember(name,{'acc','repairAcc','mag','magLayout','repairMag','gyr8000','gyr24000','gyr36000','static','repairGyr','gyroCombined'})
        meta=readmatrix(fullfile(p,[name '.meta.csv']));
        trace=readmatrix(fullfile(p,file.name));
        if strcmp(name,'gyroCombined')
            parts=readmatrix(fullfile(p,'gyroCombined.parts.csv'));
            tasks={'gyr8000','gyr24000','gyr36000','static'};
            mask=zeros(size(trace,1),1);
            first=0;
            for j=1:size(parts,1)
                last=first+parts(j,2);
                rows=trace(:,1)>first & trace(:,1)<=last;
                assert(any(rows))
                mask(rows)=original_select(p,tasks{parts(j,1)},meta,trace(rows,:));
                first=last;
            end
        else
            mask=original_select(p,name,meta,trace);
        end
        export_matrix(name,'mask',mask)
        if ismember(name,{'gyr8000','gyr24000','gyr36000'}) && isfile(fullfile(p,[name '.counts.csv']))
            global gyr_num
            export_matrix(name,'counts',gyr_num(:))
            fprintf('Selection only, faces=%d selected=%d\n',nnz(gyr_num>=50),nnz(mask))
            assert(numel(dir(fullfile(p,'*.trace.csv')))==1 && isempty(dir(fullfile(p,'*.input.csv'))))
            return
        end
        % Reconstruct the solver inputs from the trace and original callback
        % decisions. The C++ .input.csv files are comparison targets only.
        fitRows=logical(mask);
        if strcmp(name,'gyroCombined') && any(parts(:,1)~=4)
            fitRows=fitRows & trace(:,1)<=sum(parts(parts(:,1)~=4,2));
        end
        if contains(name,'mag','IgnoreCase',true)
            axes=7:9;
        elseif contains(name,'acc','IgnoreCase',true)
            axes=1:3;
        else
            axes=4:6;
        end
        for k=3:numel(meta)
            cols=3+(k-3)*meta(2)+axes;
            export_matrix(sprintf('%s_%d',name,meta(k)),'input',trace(fitRows,cols))
        end
    end
end
for file=dir(fullfile(p,'*.pack.csv'))'
    name=erase(file.name,'.pack.csv');
    args=sscanf(name,'model%d_id%d');
    models={'VDSuit','','VDSuitFull','mHandPro','DreamsCapX1'};
    % Only exercise the original packet constructors in memory. No port binding.
    v=VDWAP(models{args(1)+1});v.isEncrypt=0;
    id=args(2);
    raw=readmatrix(fullfile(p,file.name));
    payload=raw(:,1:28)';
    stream=[v.ReadCalibrationFirstOrder(id);v.ReadCalibrationTimeOrder(id);...
        v.CalibrationFirstAllOrder(id,payload(:)')];
    for k=1:3
        data=payload((k-1)*9+(1:9),:);
        stream=[stream;v.CalibrationFirstSingleOrder(id,data(:)',k)];
    end
    stream=[stream;v.CalibrationTimeOrder(id,raw(:,29))];
    export_matrix(name,'wire',stream)
end
for file=dir(fullfile(p,'stream*.packets.csv'))'
    name=erase(file.name,'.packets.csv');
    args=sscanf(name,'stream%d_%d_%d');
    models={'VDSuit','','VDSuitFull','mHandPro','DreamsCapX1'};
    v=VDWAP(models{args(1)+1});v.isEncrypt=0;
    data=readmatrix(fullfile(p,file.name));
    export_matrix(name,'rows',read_stream(v,args(2),data))
    if args(2)==0 && args(3)==0
        export_matrix(sprintf('stream%d',args(1)),'wire',stream_orders(v,args(1)))
    end
end
if isfile(fullfile(p,'gyro-grid.source.csv'))
    grid=readmatrix(fullfile(p,'gyro-grid.source.csv'));
    export_matrix('gyro-grid','result',gyro_grid(grid))
end
if isfile(fullfile(p,'parameter-grid.source.csv'))
    d=readmatrix(fullfile(p,'parameter-grid.source.csv'));
    export_matrix('parameter-grid','grade',original_parameter_check(d))
end
if isfile(fullfile(p,'chunks.mat'))
    [data,meta]=loadSaveAllData(fullfile(p,'chunks.mat'));
    assert(meta.MatNumber>1)
    export_matrix('chunks','rows',data)
    % Verify the original loader ignores extra Qt metadata. Generate a v7
    % compressed file plus a traditional header-only v6 control in memory.
    chunks=load(fullfile(p,'chunks.mat'));
    assert(isfield(meta,'VDQt') && size(meta.VDQt.frames,1)==size(data,1))
    assert(sum(meta.VDQt.batches(:,2))==size(data,1))
    save(fullfile('results','chunks-v7.mat'),'-struct','chunks','-v7')
    chunks.Param=rmfield(chunks.Param,'VDQt');
    save(fullfile('results','chunks-v6.mat'),'-struct','chunks','-v6')
    sample_parameters
end
cases=dir(fullfile(p,'*.input.csv'));
cachedTask='';
assert(~isempty(cases)||~isempty(dir(fullfile('results','*.result.csv')))||...
    ~isempty(dir(fullfile('results','*.grade.csv'))),'No input matrices')
for i=1:numel(cases)
    name=erase(cases(i).name,'.input.csv');
    if strcmp(name,'motor')
        meta=readmatrix(fullfile(p,'motor.meta.csv'));
        trace=readmatrix(fullfile(p,'motor.trace.csv'));
        options=jsondecode(fileread(fullfile(p,'motor.options.json')));
        old=[];circles=10;
        if isfield(options,'oldG'),old=options.oldG;end
        if isfield(options,'circles'),circles=options.circles;end
        [D,av,sd]=original_motor_input(trace(:,4:18),old);
        export_matrix(name,'input',D)
        export_matrix(name,'mask',ones(size(D,1),1))
        [s,r,e,rate,err,first,last]=original_motor(D(:,1:3),D(:,4:5),circles);
        node=sprintf('motor_%d',meta(3));
        export_matrix(node,'result',[s r e])
        metrics=[rate 3600-err first last];
        if isfinite(av),metrics=[metrics av sd];end
        export_matrix(node,'metrics',metrics)
        if isfield(options,'synthetic') && options.synthetic
            % Synthetic run only. The 5-turn denominator is singular; retain
            % observations separately, never as speed inputs or a PASS metric.
            i=(0:3200)';
            t=[i*.01 i*.00998];
            for scale=[1 1.0001 .9999]
                g=zeros(numel(i),3);
                g(i>100 & i<=3100,3)=pi/3*scale;
                [s5,r5,e5]=getMotorSpeed(g,t,5);
                fprintf('5 turns scale=%.8g speed=%.17g ratio=%.17g error=%.17g\n',scale,s5,r5,e5);
            end
        end
        continue
    end
    D=readmatrix(fullfile('results',cases(i).name));
    if startsWith(name,'repairMag') || startsWith(name,'repairAcc')
        [b,Y,sd]=original_repair(D,startsWith(name,'repairMag'));
        assert(sd<=.2)
        export_matrix(name,'metrics',sd)
        export_matrix(name,'params',[b' 1 1 1 0 0 0 1]);
        export_matrix(name,'corrected',Y)
    elseif startsWith(name,'repairGyr')
        b=-mean(D);
        export_matrix(name,'params',[b 1 1 1 0 0 0 1]);
        export_matrix(name,'corrected',D+b)
    elseif startsWith(name,'acc') || startsWith(name,'mag')
        [W,b,Y,R,ww,bb]=original_fit(D,1+2*startsWith(name,'mag'));
        export_matrix(name,'params',[b' diag(W)' W(1,2:3) W(2,3) R]);
        export_matrix(name,'corrected',Y)
        export_matrix(name,'iterations',[vertcat(ww{:}) reshape([bb{:}],[],1)])
    elseif startsWith(name,'gyroCombined_')
        id=sscanf(name,'gyroCombined_%d');
        % All nodes share the same segment boundaries and original callback mask.
        if ~strcmp(cachedTask,'gyroCombined')
            cachedTask='gyroCombined';
            cachedParts=readmatrix(fullfile(p,'gyroCombined.parts.csv'));
            cachedMeta=readmatrix(fullfile(p,'gyroCombined.meta.csv'));
            cachedTrace=readmatrix(fullfile(p,'gyroCombined.trace.csv'));
            cachedMask=logical(readmatrix(fullfile('results','gyroCombined.mask.csv')));
        end
        parts=cachedParts;meta=cachedMeta;trace=cachedTrace;mask=cachedMask;
        c=3+(find(meta(3:end)==id)-1)*meta(2);
        args=cell(1,4);time=[];first=0;signal=zeros(1,5);
        for j=1:size(parts,1)
            last=first+parts(j,2);
            k=parts(j,1);signal(k)=1;
            selected=mask & trace(:,1)>first & trace(:,1)<=last;
            args{k}=trace(selected,c+(4:6));
            T=trace(selected,c+(10:11));time=[time;T-T(1,:)];
            first=last;
        end
        signal(5)=parts(1,3);
        if parts(1,4)
            [rate,W,b,~,ww,bb]=original_GYRCalibrationFunctionWithSpeed(args{:},time,signal,parts(1,5),parts(1,6),parts(1,7));
        else
            [rate,W,b,~,ww,bb]=original_GYRCalibrationFunction(args{:},time,signal);
        end
        if ~isempty(ww),export_matrix(name,'iterations',[vertcat(ww{:}) reshape([bb{:}],[],1)]),end
        export_matrix(name,'params',[b diag(W)' W(1,2:3) W(2,3) rate]);
        export_matrix(name,'corrected',D*W+b)
    elseif startsWith(name,'gyr') || startsWith(name,'static')
        speed=strsplit(name,'_');
        seg=find(strcmp(speed{1},{'gyr8000','gyr24000','gyr36000','static'}));
        if ~strcmp(cachedTask,speed{1})
            cachedTask=speed{1};
            cachedMeta=readmatrix(fullfile(p,[cachedTask '.meta.csv']));
            cachedTrace=readmatrix(fullfile(p,[cachedTask '.trace.csv']));
            cachedMask=logical(readmatrix(fullfile('results',[cachedTask '.mask.csv'])));
        end
        meta=cachedMeta;trace=cachedTrace;mask=cachedMask;
        c=3+(find(meta(3:end)==str2double(speed{2}))-1)*meta(2);
        time=trace(mask,c+(10:11));time=time-time(1,:);
        args=cell(1,4);args{seg}=D;
        options=jsondecode(fileread(fullfile(p,[speed{1} '.options.json'])));
        useTime=seg==4;
        if isfield(options,'time'),useTime=options.time;end
        [rate,W,b,~,ww,bb]=original_GYRCalibrationFunction(args{:},time,[1:4==seg,useTime]);
        if ~isempty(ww),export_matrix(name,'iterations',[vertcat(ww{:}) reshape([bb{:}],[],1)]),end
        export_matrix(name,'params',[b diag(W)' W(1,2:3) W(2,3) rate]);
        export_matrix(name,'corrected',D*W+b)
    end
end
end

function mask=original_select(p,name,meta,trace)
global VDWap data_init count_num0 acc_data acc_num mag_data GetDataInit
global mag_sign endtime choose_mode vd_time
global stop_sign Zerobias_Cor gyr_data_static gyr_data_8000 gyr_data_24000 gyr_data_36000 h_gyr
stop_sign=0;Zerobias_Cor=strcmp(name,'repairGyr');h_gyr=[];
gyr_data_static=[];gyr_data_8000=[];gyr_data_24000=[];gyr_data_36000=[];
ui.show_edit.String="";
ui.motorSpeed_popupmenu.Value=find(strcmp(name,{'gyr8000','gyr24000','gyr36000'}));
ids=meta(3:end);width=meta(2);
VDWap=struct('frequency',meta(1));count_num0=0;acc_data=[];acc_num=[];
mag_data=[];GetDataInit=[];mag_sign=0;endtime=35;choose_mode=3;
if strcmp(name,'repairMag')
    options=jsondecode(fileread(fullfile(p,'repairMag.options.json')));
    if isfield(options,'gym') && options.gym,endtime=85;end
end
if width==10,choose_mode=5;end
if strcmp(name,'magLayout')
    % Diagnostic control only. Repack each 15-column node into 10 columns
    % for the unchanged get_mag callback. Fit inputs still use raw MAG xyz.
    assert(width==15)
    if isfile(fullfile(p,'mag.trace.csv'))
        assert(isequal(trace,readmatrix(fullfile(p,'mag.trace.csv'))))
    end
    trace=trace(:,[1:3 3+getDataIndex(0:numel(ids)-1,width,1:10)]);
    width=10;
end
idx=[find([true;diff(trace(:,1))~=0]);size(trace,1)+1];
if strcmp(name,'repairAcc')
    assert(width==10)
    mask=original_repair_select(trace,idx,ids);
    return
end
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
    elseif startsWith(name,'gyr') || strcmp(name,'static') || strcmp(name,'repairGyr')
        oldRows=size(gyr_data_static,1)+size(gyr_data_8000,1)+size(gyr_data_24000,1)+size(gyr_data_36000,1);
        if startsWith(name,'gyr')
            get_gyrWithSpeed(ui,ids)
        else
            get_gyrWithStill(ui,ids)
        end
        added=size(gyr_data_static,1)+size(gyr_data_8000,1)+size(gyr_data_24000,1)+size(gyr_data_36000,1)-oldRows;
        if added,mask(rows(end-added+1:end))=1;end
        if stop_sign,break,end
    else
        n=size(mag_data,1);
        get_mag([],[],struct(),ids)
        mask(rows)=size(mag_data,1)>n;
        if vd_time>endtime,break,end
    end
end
end

function export_matrix(name,kind,M)
assert(all(isfinite(M(:))) && isreal(M))
dlmwrite(fullfile('results',[name '.' kind '.csv']),M,'precision','%.17g');
end

function rows=read_stream(v,layout,data)
clear global Node_get
width=10+5*(layout==2);
formats={'BeforeAndAfter','BeforeAndAfter','QuatRawTims'};
devices={'X1','','VDSuitFull','mHandPro','X1'};
fn=['original_ReadData' formats{layout+1} devices{v.SuitType+1}];
assert(strcmp(which(fn),fullfile(pwd,[fn '.m'])))
v.Temp_b=[];v.Node=[];
v.Node_IdxLast=zeros(1,v.NodesNum);
v.base_dataLast=zeros(1,v.NodesNum*width);
v.sensorTime_t0_df=zeros(1,v.NodesNum);
v.sensorTime_t0_last=zeros(1,v.NodesNum);
rows=[];
for host=unique(data(:,1),'stable')'
    [block,~,status]=feval(fn,v,data(data(:,1)==host,2),host);
    if isempty(block)
        assert(status==3 && (v.SuitType==0 || v.SuitType==4) && host==1)
        continue
    end
    assert(status==1)
    if size(block,2)==v.NodesNum*width
        block(:,end+1)=0;
    end
    rows=[rows;block];
end
assert(~isempty(rows))
end

function wire=stream_orders(v,model)
if model==2
    ids={[0 4 5 8 16 17 22 26]};qids=ids;stop={0};
elseif model==3
    ids={0 1};qids=ids;stop=ids;
elseif model==4
    ids={0 1 2};qids={0 5 8};stop=ids;
else
    ids={0};qids=ids;stop=ids;
end
wire=[];
for k=ids, wire=[wire;v.DataBeforeOrder(k{1})]; end
for k=ids, wire=[wire;v.DataAfterOrder(k{1})]; end
for k=qids, wire=[wire;v.QuaRawTimeOrder(k{1})]; end
for k=stop, wire=[wire;v.StopDataOrder(k{1})]; end
end

function results=gyro_grid(raw)
results=zeros(60,18); row=0;
for mask=1:15
    for useTime=0:1
        for measured=0:1
            signal=[bitget(mask,1:4) useTime]; args=cell(1,4); t=[]; X=[]; Y=[];
            speeds=[.173719050009929 .519224461179166 .764623027171845];
            if measured,speeds=[.1736 .5192 .7645];end
            for k=1:4
                if ~signal(k),continue,end
                d=raw(raw(:,1)==k,2:end);
                args{k}=d(:,1:3);
                t=[t;d(:,4:5)-d(1,4:5)];
                if k<4
                    X=[X;args{k}]; Y=[Y;speeds(k)*ones(size(d,1),1)];
                end
            end
            if isempty(X), X=args{4}; Y=zeros(size(X,1),1);end
            if measured
                [rate,W,b]=GYRCalibrationFunctionWithSpeed(args{:},t,signal,speeds(1),speeds(2),speeds(3));
            else
                [rate,W,b]=GYRCalibrationFunction(args{:},t,signal);
            end
            row=row+1;
            before=sqrt(mean((module(X)-Y).^2));
            after=sqrt(mean((module(X*W+b)-Y).^2));
            results(row,:)=[mask useTime measured rate b reshape(W',1,[]) before after];
        end
    end
end
end

function sample_parameters
% Synthetic non-contiguous node IDs, empty cells, integer data and long fields.
can=struct('need',logical([1 1 1 1]),'node',uint8([1 5]));
for key={'a','g','m','t'}
    can.(key{1})=cell(27,1);
end
for id=[1 5 17:21]
    can.a{id+1}=[id*1e-3 -.002 .003 1.02 .98 1 -.001 .005 .002];
    can.g{id+1}=single([.002 .004 .003 1.01 1 1 -.007 .004 .01]);
    can.m{id+1}=[.003 .002 .001 1.04 .99 1 0 0 0];
    can.t{id+1}=1+id*1e-7;
end
CalibrationParam.CanAll=can;
CalibrationParam.MotorList=int32(7);
motor=struct('MotorID',int32(7),'description','合成电机');
for speed=[8000 24000 36000]
    slot=sprintf('Speed%d',speed);
    motor.(slot)=struct('CirclesNum',10,'MotorSpeed',speed*.0000217,'MotorErr',.03);
end
CalibrationParam.MotorParam={motor};
CalibrationParam.source_description_for_roundtrip_check='仅用于离线验证';
CalibrationParam.unusedCell=cell(0,1);
CalibrationParam.unusedText='';
save(fullfile('results','params-v7.mat'),'CalibrationParam','-v7')
end
