function vd_verify_mat
% Round-trip synthetic files only. Compare types, shapes and values, including
% unpopulated cells and per-hand parameters. No GUI, device or user data.
startup
assert(strcmp(pwd,fileparts(mfilename('fullpath'))))
root=getenv('VD_ROUNDTRIP');
assert(~isempty(root))
source=load(fullfile('results','params-v7.mat'));
target=load(fullfile(root,'params-qt.mat'));
same_data(source,target)
[expected,meta]=loadSaveAllData(fullfile('results','chunks-v7.mat'));
for version={'v6','v7'}
    [actual,param]=loadSaveAllData(fullfile(root,[version{1} '-qt.mat']));
    assert(isequal(expected,actual))
    assert(isequal(meta.VDQt.batches,param.VDQt.batches))
    assert(isequal(meta.VDQt.frames,param.VDQt.frames))
end
[repair,info]=loadSaveAllData(fullfile(root,'repairAcc.mat'));
header=jsondecode(info.VDQt.header);
assert(strcmp(header.mode,'after') && header.width==10)
assert(size(repair,2)==271 && sum(info.VDQt.batches(:,2))==size(repair,1))
assert(header.options.synthetic)
disp('MAT recording and parameter round-trip verified')
end

function same_data(a,b)
assert(strcmp(class(a),class(b)) && isequal(size(a),size(b)))
if isstruct(a)
    assert(isequal(sort(fieldnames(a)),sort(fieldnames(b))))
    for f=fieldnames(a)'
        same_data(a.(f{1}),b.(f{1}))
    end
elseif iscell(a)
    for i=1:numel(a)
        same_data(a{i},b{i})
    end
else
    assert(isequaln(a,b))
end
end
