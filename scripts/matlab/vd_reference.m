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
cases=dir(fullfile(p,'*.input.csv'));
assert(~isempty(cases),'No input matrices')
for i=1:numel(cases)
    name=erase(cases(i).name,'.input.csv');
    D=readmatrix(fullfile(p,cases(i).name));
    if startsWith(name,'acc') || startsWith(name,'mag')
        [W,b,Y,R,ww,bb]=original_fit(D,1+2*startsWith(name,'mag'));
        export_matrix(name,'params',[b' diag(W)' W(1,2:3) W(2,3) R]);
        export_matrix(name,'corrected',Y)
        export_matrix(name,'iterations',[vertcat(ww{:}) reshape([bb{:}],[],1)])
    end
end
end

function export_matrix(name,kind,M)
assert(all(isfinite(M(:))) && isreal(M))
dlmwrite(fullfile('results',[name '.' kind '.csv']),M,'precision','%.17g');
end
