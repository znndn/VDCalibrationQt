function vd_mag_report(folder)
% Offline reader for scripts/compare.ps1 -MagStride. Never runs a device or a fit.
% Keep the node plots local. Review the numerical summary before sharing it.
cpp = fullfile(folder,'cpp');
ref = fullfile(folder,'matlab');
meta = readmatrix(fullfile(cpp,'mag.meta.csv'));
trace = readmatrix(fullfile(cpp,'mag.trace.csv'));
ids = meta(3:end);
assert(isrow(meta) && meta(2)==15 && ~isempty(ids) && numel(unique(ids))==numel(ids) && ...
    size(trace,2)==3+15*numel(ids),'Expected a factory MAG trace')
a = readmatrix(fullfile(ref,'mag.mask.csv'));
b = readmatrix(fullfile(cpp,'mag.mask.csv'));
assert(isequal(a,b) && isequal(size(a),[size(trace,1),1]) && all(a==0|a==1), ...
    'Different or invalid sample masks. Inspect the first mismatch before plotting.')
assert(nnz(a)>0,'No selected samples')
mask = logical(a);
out = fullfile(folder,'mag-report');
assert(~isfolder(out),'Use a new comparison directory to preserve the previous report')
mkdir(out)
lines = {sprintf('同一份出厂 MAG 记录，%d Hz，%d 行，MATLAB 与 Qt 共同入选 %d 行。',meta(1),numel(a),nnz(a)), ...
    '', '| 节点 | 首次无效轮次 MATLAB / Qt | 模长最大差 (G) | 三轴分量最大差 (G) | 模长残差 RMSE，MATLAB / Qt (G) | 九项参数最大差 (LSB) |', ...
    '| --- | --- | --- | --- | --- | --- |'};
valid = 0;
for k = 1:numel(ids)
    id = ids(k);
    % Trace stores only selected IDs, in meta order. The first three fields are metadata.
    raw = trace(mask,3+(k-1)*15+(7:9));
    assert(all(isfinite(raw(:))) && isreal(raw),'Invalid raw field values')
    [im,m,pm] = loadNode(ref,id,nnz(a));
    [iq,q,pq] = loadNode(cpp,id,nnz(a));
    if im~=0 || iq~=0
        lines{end+1} = sprintf('| %d | %d / %d | — | — | — | — |',id,im,iq); %#ok<AGROW>
        continue
    end
    valid = valid+1;
    rm = sqrt(mean((vecnorm(m,2,2)-pm(10)).^2));
    rq = sqrt(mean((vecnorm(q,2,2)-pq(10)).^2));
    diffNorm = max(abs(vecnorm(q,2,2)-vecnorm(m,2,2)));
    diffAxes = max(abs(q(:)-m(:)));
    lsb = max(abs(round(pm(1:9)*1e4)-round(pq(1:9)*1e4)));
    lines{end+1} = sprintf('| %d | 0 / 0 | %.4g | %.4g | %.6g / %.6g | %d |', ...
        id,diffNorm,diffAxes,rm,rq,lsb); %#ok<AGROW>
    drawNode(out,id,raw,m,q,diffNorm,rq)
end
fid = fopen(fullfile(out,'summary.md'),'w','n','UTF-8');
assert(fid~=-1,'Cannot open summary.md')
cleanup = onCleanup(@() fclose(fid));
fprintf(fid,'两端均得出有限实数结果的节点共 %d / %d 个。\n\n',valid,numel(ids));
fprintf(fid,'%s\n',lines{:});
fprintf(fid,'\n轮次 0 表示拟合有效，正数为首次无效轮次，负数为其他失败。表中只列原版选样路径。\n');
fprintf(fid,'模长残差按各自的拟合半径在入选样本上计算。两款软件的差值另列。采集完整性和 comparison.txt 需另行核对。\n');
fprintf('Local MAG plots and summary: %s\n',out)
end

function [iteration,y,p] = loadNode(folder,id,n)
prefix = fullfile(folder,sprintf('mag_%d.',id));
iteration = readmatrix([prefix 'invalidIteration.csv']);
assert(isscalar(iteration) && isfinite(iteration) && iteration==fix(iteration),'Invalid iteration')
y = [];
p = [];
if iteration~=0, return, end
y = readmatrix([prefix 'corrected.csv']);
p = readmatrix([prefix 'params.csv']);
assert(isequal(size(y),[n,3]) && isequal(size(p),[1,10]) && isreal(y) && isreal(p) && ...
    all(isfinite([p(:);y(:)])) && p(10)>0,'Invalid fit outputs')
end

function drawNode(out,id,raw,m,q,diffNorm,rmse)
f = figure('Visible','off','Color','w','Position',[20 20 1340 810]);
cleanup = onCleanup(@() close(f));
set(f,'DefaultAxesFontName','Microsoft YaHei','DefaultTextFontName','Microsoft YaHei')
tiles = tiledlayout(f,2,2,'TileSpacing','compact','Padding','compact');
title(tiles,sprintf('VDSuitFull    /    出厂 MAG    /    节点 %d    /    %d 个入选样本',id,size(raw,1)), ...
    'FontName','Microsoft YaHei','FontSize',17,'Color',[.07 .17 .28])
before = [.23 .40 .67];
after = [.82 .32 .10];
mag = vecnorm(raw,2,2);
allNorm = [mag;vecnorm(m,2,2);vecnorm(q,2,2)];
pad = max(.001,.08*(max(allNorm)-min(allNorm)));
lim = ceil(1.05*max(abs([raw(:);m(:);q(:)]))*10)/10;
names = {'MATLAB','Qt'};
results = {m,q};
for i = 1:2
    y = results{i};
    ax = nexttile(tiles,i);
    plot(ax,mag,'Color',before,'LineWidth',1.1)
    hold(ax,'on')
    plot(ax,vecnorm(y,2,2),'Color',after,'LineWidth',1.15)
    ylim(ax,[max(0,min(allNorm)-pad) max(allNorm)+pad])
    xlim(ax,[1 numel(mag)])
    title(ax,[names{i} '   ·   磁场模长'])
    ylabel(ax,'模长 (G)')
    xlabel(ax,'入选样本序号')
    legend(ax,{'校准前','校准后'},'Location','northeast','Orientation','horizontal','Box','off')
    grid(ax,'on')
    ax = nexttile(tiles,i+2);
    plot3(ax,raw(:,1),raw(:,2),raw(:,3),'Color',before,'LineWidth',.8)
    hold(ax,'on')
    plot3(ax,y(:,1),y(:,2),y(:,3),'Color',after,'LineWidth',.9)
    title(ax,[names{i} '   ·   三轴轨迹'])
    xlabel(ax,'X (G)')
    ylabel(ax,'Y (G)')
    zlabel(ax,'Z (G)')
    axis(ax,'equal')
    axis(ax,lim*[-1 1 -1 1 -1 1])
    view(ax,36,21)
    grid(ax,'on')
end
xlabel(tiles,sprintf('两款软件的模长最大差  %.3g G      |      Qt 模长到拟合半径的均方根误差  %.5f G', ...
    diffNorm,rmse),'FontName','Microsoft YaHei','FontSize',12)
exportgraphics(tiles,fullfile(out,sprintf('mag-%d.png',id)),'Resolution',115)
end
