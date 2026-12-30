function report = vd_calibration_lesson(useRecording)
% VD_CALIBRATION_LESSON  只读练习，配合 MATLAB-MENTOR.html 使用。
% 在编辑器里按“运行”，或在这个文件所在目录输入 r = vd_calibration_lesson();
% r = vd_calibration_lesson(false) 强制用合成数据，便于换电脑复习。
% 不打开串口，不触发 GUI，不保存 MAT，不下发。不要把演示结果写入设备。
% 参考版本为 1229.2 的松散 .m 文件。为便于看中间量，本例按步骤拆开算法。
% MATLAB 的行从 1 开始。下文 G 指 VDCalibrationTools.m，W 指 VDWAP.m。
if nargin < 1
    useRecording = true;
end
root = fileparts(fileparts(mfilename('fullpath')));
src = fullfile(root,'local','acc-20261229-181558','selected.mat');
fprintf('\n=== 1   ID 4 从哪几列取 ACC？ ===\n');
id = 4;
cols = id*15 + (1:3);
fprintf('ID %d   ACC %d..%d   GYR %d..%d   MAG %d..%d   cell {%d}\n', ...
    id,cols(1),cols(3),id*15+4,id*15+6,id*15+7,id*15+9,id+1);
if useRecording && isfile(src)
    s = load(src,'acc_data','acc_num');
    assert(isa(s.acc_data,'double') && size(s.acc_data,2)==406, ...
        '本练习期望 Full 的出厂选样矩阵，每节点 15 列，另有一列帧尾。');
    X = s.acc_data(:,cols);  % 断点 A。G 1335。先看 size(s.acc_data) 再看 size(X)。
    fprintf('本机已入选矩阵   %d 行 × %d 列   %d 个完成方向   共 %d 次计数\n', ...
        size(s.acc_data,1),size(s.acc_data,2),nnz(s.acc_num>=50),sum(s.acc_num));
    report.source = 'local selected.mat';
else
    % 在球面上取 24 个分散方向，加入已知的比例、交叉和偏置误差。
    k = (0:23)';
    z = 1 - 2*(k+0.5)/24;
    phi = pi*(3-sqrt(5))*k;
    u = [sqrt(1-z.^2).*cos(phi),sqrt(1-z.^2).*sin(phi),z];
    ideal = 9.8*u;
    W = [1.02 .01 -.004; .01 .98 .005; -.004 .005 1.01];
    b = [.15 -.08 .04];
    X = (ideal-b)/W;
    fprintf('合成 ACC，%d 个方向，每方向示范一行，直接进入求解。\n',size(X,1));
    report.source = 'synthetic';
end

fprintf('\n=== 2   看同一次方向判定如何收下多行 ===\n');
% G 862..884、DetectorMultFace.m 23..104。假定这一批已过静稳门，
% 只重现第 50 次的两个分支。原版输入是末行的一个三维向量。
oldCenter = [1 0 0];
batch = [9.79 .03 0;9.80 .01 0;9.80 .02 0];
v = batch(end,:)/norm(batch(end,:));
theta = acos(max(-1,min(1,v*oldCenter')))*180/pi;
assert(theta < 10);
for finished = [7 23]
    count = 49 + size(v,1);
    status = 2;
    if finished + (count>=50) >= 24
        status = 3;
    end
    added = size(batch,1)*ismember(status,[1 2]);
    fprintf('夹角 %.3f 度   原有 %d 面完成   新计数 %d   状态 %d   追加 %d 行\n', ...
        theta,finished,count,status,added);
end

fprintf('\n=== 3   逐轮观察椭球变成球 ===\n');
% G 1333..1395。课堂版使用反斜杠做最小二乘，原版显式计算正规方程的逆。
% 对实对称正定矩阵，正交特征向量与开方后的特征值可构造对称平方根。
% 与原版的数值路径稍有差异，不用来做固件参数。
Y = X;
M = eye(3);
a = zeros(3,1);
for it = 1:5
    x = Y(:,1); y = Y(:,2); z = Y(:,3);
    H = [x.^2 y.^2 z.^2 2*x.*y 2*x.*z 2*y.*z 2*Y];   % 断点 B。N×9。
    assert(rank(H)==9,'独立方向不足，九个系数无法唯一确定。');
    u = H\ones(size(Y,1),1);
    u = sign(u(1))*u;
    A = [u(1) u(4) u(5);u(4) u(2) u(6);u(5) u(6) u(3)];
    [V,D] = eig(A);
    assert(all(diag(D)>0),'拟合没有得到正定椭球，请检查样本分布。');
    R = V*diag(sqrt(diag(D)))*V';
    c = R'\u(7:9);
    Y = Y*R' + c';   % 一行是一个样本，R 左乘列向量等价于行向量右乘 R 的转置。
    a = R*a + c;     % 断点 C。上一轮的平移也要经过这一轮的线性变换。
    M = R*M;
    fprintf('第 %d 轮   设计矩阵 %d × %d   模长均值 %.8f   标准差 %.8f\n', ...
        it,size(H,1),size(H,2),mean(rowLength(Y)),std(rowLength(Y)));
end
scale = 9.8/mean(rowLength(Y));
M = scale*M;
a = scale*a;
out = X*M' + a';
assert(max(abs(out(:)-scale*Y(:)))<1e-8);
report.acc9 = [a' diag(M)' M(1,2) M(1,3) M(2,3)];
report.first = [X(1,:);out(1,:)];
report.rmse = sqrt(mean(([rowLength(X) rowLength(out)]-9.8).^2,1));
fprintf('首行模长 %.7f → %.7f   同一批数据上的模长 RMSE %.7f → %.7f m/s²\n', ...
    rowLength(X(1,:)),rowLength(out(1,:)),report.rmse);
disp('九参数，依次为偏置、对角线、12/13/23 交叉项'); disp(report.acc9);
% 另一个独立检查。把九个数字还原成对称矩阵，观察舍入和矩阵次序的影响。
P = report.acc9;
S = [P(4) P(7) P(8); P(7) P(5) P(9); P(8) P(9) P(6)];
byNine = X*S' + P(1:3);
report.maxRebuildDiff = max(abs(out(:)-byNine(:)));
fprintf('完整矩阵与九参数重建的最大分量差 %.3g\n',report.maxRebuildDiff);

fprintf('\n=== 4   静态检测、静止校准与时钟是三个问题 ===\n');
% 合成教学数据。G 2691..2704 以及 FunctionBase/GB.m。
gyr = repmat([.004 -.006 .002],100,1);
gyr(1,1) = 2;   % 单个离群值
k = floor(.1*size(gyr,1));
ordered = sort(gyr,1);
trimmed = mean(ordered(k+1:end-k,:),1);
score = abs(trimmed)/(.07*pi/180);
fprintf('检测用截尾均值换算为计数   %.3f %.3f %.3f\n',score);
% GYRCalibrationFunction.m 176..179。静止校准用普通均值，这里故意保留离群点。
b0 = -mean(gyr,1);
fprintf('纯静止校准加到三轴上的偏置   %.5f %.5f %.5f rad/s\n',b0);
assert(norm(mean(gyr+b0,1))<1e-10);
sensor = (0:10)';
host = .998*sensor + .03;
fit = [sensor ones(size(sensor))]\host;  % 断点 D。斜率和截距各有什么作用？
fprintf('时间斜率 %.6f   截距 %.6f s   设备 10 s 对应 %.6f s\n',fit(1),fit(2),10*fit(1));
report.clock = fit;

fprintf('\n=== 5   MAG 球心与要加的补偿量符号相反 ===\n');
% 用六个点表示理想半径 0.45 的球，整体偏移 [+0.03 -0.02 +0.01]。
mag = .45*[eye(3);-eye(3)] + [.03 -.02 .01];
q = [-2*mag ones(size(mag,1),1)]\sum(mag.^2,2);
delta = q(1:3)';
radius = sqrt(q(4)+delta*delta');
d1 = rowLength(mag);
d2 = rowLength(mag+delta);
report.mag = [delta radius std(d1-d2) std(d2)];
fprintf('平移 %.3f %.3f %.3f   半径 %.3f   动态检测 %.6f   修复后离散度 %.6f\n',report.mag);
assert(abs(radius-.45)<1e-10 && std(d2)<1e-10);
fprintf('练习结束。结果仅在函数返回值和命令行中。\n');
end

function r = rowLength(X)
r = sqrt(sum(X.^2,2));
end
