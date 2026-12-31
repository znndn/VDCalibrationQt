function vd_check_full
% Independent Full v3 check. Preserve the batch where each frame finishes.
% Incomplete transport fragments never reach the original numeric reader:
% its empty-read path discards Temp_b, while Qt buffers a pending fragment.
startup
assert(strcmp(pwd,fileparts(mfilename('fullpath'))))
assert(strcmp(which('VDWAP'),fullfile(pwd,'VDWAP.m')))
assert(strcmp(which('original_ReadDataQuatRawTimsVDSuitFull'), ...
    fullfile(pwd,'original_ReadDataQuatRawTimsVDSuitFull.m')))
paths=splitlines(string(fileread('full-stream.txt')));
for index=1:numel(paths)
    if strlength(paths(index))==0,continue,end
    check_file(char(paths(index)),index)
end
end

function check_file(path,index)
clear global Node_get
v=VDWAP('VDSuitFull');
v.Temp_b=[];v.Node=[];
v.sensorTime_t0_df=zeros(1,v.NodesNum);
v.sensorTime_t0_last=zeros(1,v.NodesNum);
fid=fopen(path,'rt','n','UTF-8');
assert(fid>=0)
cleanup=onCleanup(@() fclose(fid));
h=jsondecode(fgetl(fid));
assert(h.model==2 && h.width==15 && strcmp(h.mode,'qua') && ~strcmp(h.task,'gyroCombined'))
ids=h.nodes(:)';
cols=getDataIndex(ids,15,1:15);
buf=[];n=0;batch=0;worst=0;frames=0;
last=nan(1,numel(ids));jumps=zeros(1,numel(ids));
while true
    line=fgetl(fid);
    assert(ischar(line),'VDR missing end')
    b=jsondecode(line);
    if isfield(b,'samples')
        assert(b.samples==n && b.end==batch && isempty(buf) && n>0 && ~ischar(fgetl(fid)))
        break
    end
    batch=batch+1;
    bytes=sscanf(b.rx,'%2x');
    assert(numel(bytes)*2==numel(b.rx))
    buf=[buf; double(bytes)]; %#ok<AGROW>
    count=0;
    while numel(buf)-count>=4
        assert(buf(count+1)==91,'Invalid Full header at batch %d',batch)
        len=256*buf(count+3)+buf(count+4)+6;
        assert(len>17 && len<=881 && mod(len-17,32)==0)
        if count+len>numel(buf),break,end
        count=count+len;
    end
    if count==0
        assert(isempty(b.rows),'Unexpected row at batch %d',batch)
        continue
    end
    [ref,~,status]=original_ReadDataQuatRawTimsVDSuitFull(v,buf(1:count),b.t);
    buf=buf(count+1:end);
    assert(status==1 && isempty(v.Temp_b),'Original reader rejected batch %d',batch)
    rows=b.rows;
    if isvector(rows),rows=rows(:)';end
    assert(size(rows,1)==size(ref,1) && size(rows,2)==2+numel(cols), ...
        'Row count or width at batch %d',batch)
    assert(isequal(rows(:,2),ref(:,end)),'Frame tail mismatch at batch %d',batch)
    expected=ref(:,cols);
    delta=abs(rows(:,3:end)-expected);
    assert(all(delta(:)<=1e-9+1e-8*abs(expected(:))),'Raw values differ at batch %d',batch)
    worst=max(worst,max(delta(:)));
    for k=1:size(rows,1)
        live=logical(bitget(uint32(rows(k,1)),ids+1));
        t=expected(k,11:15:end);
        jumps=jumps+double(live & t<last);
        last(live)=t(live);
    end
    n=n+size(rows,1);
    frames=frames+numel(expected);
end
fprintf('FULL_STREAM %d batches=%d rows=%d values=%d max=%.12g backwardNodes=%s PASS\n', ...
    index,batch,n,frames,worst,mat2str(ids(jumps>0)));
end
