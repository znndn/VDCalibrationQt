function vd_capture
startup
assert(strcmp(which('VDWAP'),fullfile(pwd,'VDWAP.m')))
port=getenv('VD_CONFIRMED_PORT'); assert(~isempty(regexp(port,'^COM[0-9]+$','once')))
out=getenv('VD_OUT');assert(isfolder(out));
copyfile('version.csv',out)
global rawRx wireStart
wireStart=java.lang.System.nanoTime()/1e9;
v=VDWAP('VDSuitFull');
v.BindCOMMoudle(port,3000000);
closePort=onCleanup(@() v.Close());
assert(v.Connect()==1,'No handshake')
assert(numel(rawRx)>=42)
v.DeviceVersion=rawRx(end-3); % explicit identity check; new Connect leaves this field empty
fprintf('Handshake length %d, cmd %02x, status %d, type %d, %.3f V, %d Hz, codec %d\n',numel(rawRx),rawRx(7),rawRx(10),v.DeviceVersion,v.Voltage,v.frequency,v.DecryptVersion)
assert(numel(rawRx)>=42 && rawRx(1)==91 && rawRx(end-1)==93 && mod(sum(rawRx(1:end-1)),256)==rawRx(end))
assert(rawRx(7)==128 && rawRx(10)==1 && v.frequency>0 && v.DeviceVersion==3,'Unexpected device, stopped')
disconnect=onCleanup(@() v.DisConnect());
v.Open()
if strcmp(getenv('VD_TASK'),'probe')
    params=cell(17,2);status=zeros(17,2);
    for id=0:16
        [params{id+1,1},status(id+1,1)]=v.ReadCalibrationRaw(id);
        [params{id+1,2},status(id+1,2)]=v.ReadCalibrationTime(id);
        fprintf('ID %d raw %d (%d rows), time %d (%d)\n',id,status(id+1,1),size(params{id+1,1},1),status(id+1,2),numel(params{id+1,2}))
        save(fullfile(out,'backup.mat'),'params','status')
    end
    for mode={'before','after','qua'}
        record(v,0:26,mode{1},'view',out,4)
    end
else
    if strcmp(getenv('VD_TASK'),'static')
        record(v,0:26,'qua','static',out,35)
    elseif strcmp(getenv('VD_TASK'),'acc')
        record(v,0:26,'qua','acc',out,600)
    elseif strcmp(getenv('VD_TASK'),'mag')
        record(v,[1 4],'qua','mag',out,36)
        record(v,[1 4],'after','repairMag',out,36)
    else
        id=str2double(getenv('VD_NODE'));
        [old,status]=v.ReadCalibrationRaw(id);
        assert(status==1)
        save(fullfile(out,'old.mat'),'old')
        record(v,id,'qua','motor',out,650)
    end
end
end

function record(v,ids,mode,task,out,timeout)
global rawRx
global VDWap data_init acc_data count_num0 acc_num vd_hint
VDWap=v;count_num0=0;acc_num=[];previous=-1;
finished=false;lastData=0;
v.Open();v.FastRecover();
stop=onCleanup(@() v.StopData());
width=10;
switch mode
    case 'before',v.SendDataBefore(ids);
    case 'after',v.SendDataAfter(ids);
    case 'qua',v.SendQuaRawTime(ids);width=15;
end
f=fopen(fullfile(out,[mode '.vdr']),'w');
assert(f>0);closeFile=onCleanup(@() fclose(f));
header=struct('vdr',1,'model',2,'width',width,'nodes',{{}},'hz',v.frequency,'mode',mode,'task',task,'options',struct('source','MATLAB','wire','wire.tsv'));
header.nodes=num2cell(ids);
if strcmp(task,'motor')
    load(fullfile(out,'old.mat'),'old')
    header.options.oldG=old(1,10:18);
    header.options.speed=str2double(getenv('VD_SPEED'));
    header.options.circles=str2double(getenv('VD_CIRCLES'));
    header.options.motorId=str2double(getenv('VD_MOTOR'));
end
fprintf(f,'%s\n',jsonencode(header));
n=0;count=0;online=[];started=java.lang.System.nanoTime()/1e9;
while true
    pause(.012);
    rawRx=[];
    if width==15
        [D,node,status]=v.ReadDataQuatRawTims();
    else
        [D,node,status]=v.ReadDataBeforeAndAfter();
    end
    t=java.lang.System.nanoTime()/1e9-started;
    if ~isempty(rawRx)
        lastData=t;
        fprintf(f,'{"t":%.17g,"rx":"',t);fprintf(f,'%02x',rawRx);fprintf(f,'","tx":"","rows":[');
        if status==1
            online=union(online,node);
            for k=1:size(D,1)
                if k>1,fprintf(f,',');end
                fprintf(f,'[%d,%d',sum(2.^node),D(k,end));
                fprintf(f,',%.17g',D(k,getDataIndex(ids,width,1:width)));
                fprintf(f,']');
            end
            n=n+size(D,1);
            if strcmp(task,'motor') && mod(count,20)==0
                file=fopen(fullfile(out,'speed.txt'),'w');
                if file>0
                    fprintf(file,'%.3f %d %.6f',t,n,mean(module(D(:,ids(1)*15+(4:6)))));
                    fclose(file);
                end
            end
            if strcmp(task,'acc')
                data_init=D;
                get_acc([],[],struct(),ids);
                faces=sum(acc_num>=50);
                finished=faces>=24;
                if faces~=previous || mod(count,5)==0
                    file=fopen(fullfile(out,'progress.txt'),'w','n','UTF-8');
                    if file>0
                        fprintf(file,'%d\n%d\n%d\n%s',faces,n,size(acc_data,1),vd_hint);
                        fclose(file);
                    end
                    previous=faces;
                end
            end
        end
        fprintf(f,']}\n');count=count+1;
    end
    if finished||t>timeout||isfile(fullfile(out,'stop'))||t-lastData>5,break,end
end
fprintf(f,'{"end":%d,"samples":%d}\n',count,n);
fprintf('%s rows %d batches %d online %s\n',mode,n,count,mat2str(online))
if strcmp(task,'acc')
    save(fullfile(out,'selected.mat'),'acc_data','acc_num')
    if finished
        for id=ids
            [W,b,Y,R]=original_fit(acc_data(:,id*15+(1:3)),1);
            dlmwrite(fullfile(out,sprintf('acc_%d.params.csv',id)),[b' diag(W)' W(1,2:3) W(2,3) R],'precision','%.17g');
        end
    end
end
end
