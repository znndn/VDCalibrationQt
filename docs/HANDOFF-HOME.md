# 居家离线交接 · 2026-12-30 北京时间

**可在公司审查和离线试用。出厂 MAG 仍禁写，电机的非 10 圈结果不能用于实测速度。** 现场记录见 [HANDOFF.md](HANDOFF.md)。本次无硬件，未打开串口、操作电机、导入设备凭据或进行参数读写、恢复和 Reset。

## 公司端先看这里

仓库为私有 znndn/VDCalibrationQt。起点是 origin/feature/vd-calibration 的 50efd4eb488671b1e4bf2d50801bf817f888c27e。起始 main 为 2d84d78，与开发分支双向差异为 1 / 4。居家工作全部在 codex/home-offline-1229，原开发分支和 main 保持不动。

在已有仓库中执行以下命令。最后一条可选，目标目录应尚不存在，可保留当前工作区及未提交改动。

~~~powershell
git status -sb
git remote -v
git fetch origin
git log --oneline origin/feature/vd-calibration..origin/codex/home-offline-1229
git diff --stat origin/feature/vd-calibration...origin/codex/home-offline-1229
git worktree add --detach ../VDCalibrationQt-home-review origin/codex/home-offline-1229
~~~

| 提交 | 审查重点 |
| --- | --- |
| 9b1877a | MAG 掩码、并集评估、单通道测试和 MATLAB 布局对照 |
| 96b5073 | 录制异常收尾、回放、联合段、检测和参数导出 |
| 58736b5 | 真正的五圈样例、速度准入、MAT 与本地电机库回退 |
| 8c3ac68 | 回放显示逐节点 MAG 分歧，两种布局离屏测试 |
| d208b08 | 独立重建修复 ACC 和联合 GYR 掩码、各节点求解输入、拒绝残缺参考目录 |
| 4504cd1 | 单独的离线试用版、部署验包脚本及[演示稿](DEMO.md) |

## 可复跑环境与结果

家里原有的 Qt 6.12.1 是 MinGW 套件。本轮在忽略目录中准备了 Qt 6.9.3 MSVC x64，使用本机 MSVC 19.52.37032、CMake 3.30.5、Ninja 1.12.1、Eigen 3.4.0、MATLAB R2025b 25.2.0.2998904。公司 MSVC 2022 工具链仍需单独复建。

使用用户提供的出厂校准Full+mHand20261229.2.rar 副本，内部目录出厂校准Full+mHand20260717，界面标题 Calibration Tools 1229.2。只在本地提取原回调和包内 FunctionBase。指纹为 SHA-256。

| 文件 | 哈希 |
| --- | --- |
| 原 RAR | 8EDEF6B0E0303C3DB0B40A0ED8864C2D4C76AC4F66E31AB8799806DCF7E0C6BB |
| VDCalibrationTools.m | 0954CB9B5DA05A46A7FAC73F76948EBCB5F89ED0D1B6031ED804CEE97EC288BD |
| VDCalibrationTools.fig | B8F2273671892EC3204C2D512168A1036EA8F8B2ED14D8CF829699485A49C5D7 |

按 [README](../README.md) 设置工具路径后，在独立工作区根目录运行。MATLAB 只传新版源码目录，不传任何采集参数。

~~~powershell
.\scripts\build.ps1 -Config Release -Reconfigure -SmokeTest -Deploy
ctest --test-dir build/release --output-on-failure --no-tests=error
.\build\release\bin\test_mag_stride.exe
$source = (Resolve-Path '.\local\original\出厂校准Full+mHand20260717').Path
.\scripts\compare.ps1 -Source $source
.\scripts\build.ps1 -Config Debug -Reconfigure -SmokeTest
ctest --test-dir build/debug --output-on-failure --no-tests=error
~~~

| 验证 | 本轮结果 |
| --- | --- |
| 改动前 Release | 冒烟通过，CTest 11/11，MATLAB 合成对照 64/64 |
| 常规 Release / Debug / 离线 Release | 冒烟通过，各自 CTest 16/16。异常收尾另连续跑 10 次通过 |
| 原生回放 | 12 份合成 VDR 逐份重新加载，复算报告与首次生成的对应文件逐个哈希相同 |
| 最终 MATLAB 合成对照 | 98/98，通过原容差。含独立诊断控制组，不代表 98 次实机试验 |
| 单份记录对照 | 从试用 ZIP 解压的 mag 9/9、repairMag 7/7，单独的 gyroCombined 7/7 |
| 试用包 | 解压到新目录，移除外部 Qt 搜索路径，PATH 只保留 Windows 和 System32。Windows、offscreen 两个平台启动通过。三份 GUI 和命令行回放的掩码及两节点参数逐文件一致 |

最终 98 份矩阵的最大绝对差如下。掩码和协议报文要求完全相等，其余逐元素门限仍为 1e-9 + 1e-8 × |MATLAB 值|。

| 内容 | 数量 | 最大绝对差 |
| --- | ---: | ---: |
| 选样掩码 | 11 | 0 |
| 拟合输入 | 22 | 0 |
| 参数（含半径或时间比例） | 22 | 9.91e-15 |
| 校正后数据 | 22 | 2.31e-14 |
| ACC / MAG 迭代 | 6 | 5.33e-15 |
| 组帧和分块尾块 | 11 + 1 | 0 |
| 电机及两节点姿态 | 3 | 1.06e-10 以内 |

基线中 MATLAB 求解直接读取 C++ 入选矩阵。现在从同一份解码 trace、编号及分段边界出发，用原回调独立选样并重建输入。六面 ACC 修复提取原判断段，入选 897 行。联合 GYR 各档分别初始化，18,660 行中入选 11,793 行，掩码完全一致。电机仍从已经过旧 GYR 参数补偿的输入开始。组帧在内存中完成，未核验真实设备应答。比较器现在也会拒绝缺少预期文件的参考目录，删除掩码的反例以前会误报通过。

本地证据保存在忽略目录。基线为 local/compare-20261230-001205-149，最终为 local/compare-20261230-003145-237。查看 comparison.txt、matlab/version.csv 和本次隔离目录 build/matlab/73d98105392b477db0463a42374c59ce/reference.log。试用包验证位于 local/package-test-20261230-003140-822，ZIP 位于 dist/VDCalibrationQt-offline-x64-20261230-003140-822.zip，SHA-256 为 B645B39021CEC6A154B336427FB79D94A5DEC388D9A844A31BF6C3DA9C99CEB6。包内有程序、Qt 和 MSVC Release 依赖、平台插件、相对路径配置、三个合成示例和说明。其他电脑按 README 重新生成，文件时间和哈希可变化。

## MAG 的实际差异

原版 get_mag 在本批加入历史后，以固定 10 列取 7–9 分量，样本标准差超过 0.007 即整批入选。出厂求解则用 15 列布局取真实 MAG。测试只记录 ID 1、4，未记录节点在参考重建中补零。按 10 列索引时，ID 1 实际对应自己的 ACC Y、ACC Z、GYR X，ID 4 落在未选中的 ID 3。不能从该样例推断现场未记录列的实际值。

两批各一行，时间 5.00 s 和 5.01 s，单分量从 0 变到 0.1。正式 Qt 工程和隔离 MATLAB 均得到下列入选数。MATLAB 布局对照先将每节点的前 10 列独立重排给未修改的 get_mag，出厂求解仍取原始 15 列里的磁场。两行信号不能拟合九参数。

| 单一变化 | 原版 | 按布局 |
| --- | ---: | ---: |
| 15 列，ID 4 MAG X | 0 | 1 |
| 15 列，ID 1 ACC Y | 1 | 0 |
| 10 列，ID 4 MAG X | 1 | 1 |
| 10 列，ID 1 ACC Y | 0 | 0 |

| 4665 行合成记录 | 原版 | 按布局 | 交集 | 分歧 | 首次分歧（从 1 计） |
| --- | ---: | ---: | ---: | ---: | --- |
| mag，15 列 | 336 | 3000 | 336 | 2664 | 第 167 批，第 499 行，5.01 s |
| repairMag，10 列 | 3000 | 3000 | 3000 | 0 | 无 |

两个节点的磁场轨迹在此合成器中完全相同，分别求解得到同样的差值。下表是出厂样例，顺序为偏置、对角、交叉 12/13/23。各节点原始精度值由 mag-stride 命令生成。

| 参数 | 原版 | 按布局 |
| --- | ---: | ---: |
| bx | -0.029828546 | -0.029861437 |
| by | 0.009294402 | 0.009304651 |
| bz | -0.020855731 | -0.020878728 |
| w11 | 0.994284860 | 0.995381235 |
| w22 | 0.929440195 | 0.930465068 |
| w33 | 1.042786560 | 1.043936418 |
| w12 / w13 / w23 | 0 / 0 / -7.86e-18 | 0 / 0 / 6.49e-17 |

在相同 3000 行并集上，模长残差为校正模长减各自拟合半径。样本与拟合数据有重叠，不能当作独立测试集。

| 节点 | 半径 G（原版 / 布局） | 模长 RMSE G（原版 / 布局） | 校正值之差的 X / Y / Z 均方根 G |
| --- | --- | --- | --- |
| 1 | 0.42754249 / 0.42801393 | 5.35e-17 / 2.20e-16 | 0.00023656 / 0.00023517 / 0.00033315 |
| 4 | 0.42754249 / 0.42801393 | 5.35e-17 / 2.20e-16 | 0.00023656 / 0.00023517 / 0.00033315 |

选样改变了估计半径和校正尺度，最大参数绝对差约 0.00115。两条路径都能把理想椭球映射到各自的球面，极小的模长残差不足以判定哪条更准确。三轴差反映两种输出之间的差距，现场尚无逐轴真值。10 列 repairMag 仅修正偏置，节点 1、4 的两路径九参数和输出分别完全一致，模长 RMSE 同为 0.01403937 G。

## 中断与电机

- 录制队列在未显式结束时会排空队列并标记中断。此前即使标记中断，达标 ACC、基础检测和外层联合 GYR 仍返回成功。修复后对应命令行退出码为 2、1、1，ACC 离屏测试返回 2。诊断报告可保留，参数导出与正常评级受阻。新增用例还覆盖同一时间戳的收发顺序、空批、短尾批、写线程失败、整行截断、尾后附加和倒序。
- 原版比例为 360 × 圈数 / (360 × 圈数 − (3600 − 积分角))。旧测试把 10 圈数据传给 5 圈参数，比例仍为 1。新样例为 100 Hz，前后各静置 1 s，中间 3000 个间隔以 π/3 rad/s 旋转，实际积分 1800°，分母为零。
- 本机 MATLAB 对理想五圈给出约 2.86e13 rad/s。角速度乘 1.0001 和 0.9999 时分别为 10473.02 与 −10470.93 rad/s，微小数值误差会改变符号。这三行观察仅在日志中，未计入通过项。C++ 拒绝非正或近零分母，有限正值仍可作诊断。10 圈对照为 3600°、比例 1、速度约 1.0471975512 rad/s。
- 保存速度依据明确的可用性判断，不再依靠提示条数。合成、缺帧、中断、缺原 GYR、圈数非 10、积分偏离超过半圈等情形不能保存。MAT / 本地电机库读入的档位必须有 10 圈记录及有限正速度。缺档即整组回退。导入已有文件时无法从单个速度反证当时实际转过的圈数。

## 回公司后最短验证顺序

1. 先在独立工作区运行上述构建和对照。经允许的现场数据在公司本机复跑。12 月 29 日的 ACC 24 面、静止 GYR、24000 档 10 圈及 Qt 只读采集均来自原交接，家中没有复测。
2. 现场核实设备、线缆、电量、串口占用及操作员就绪。先只读验证新版后台录制及中断收尾，检查帧序、错误、缺帧、队列峰值、尾块与回放顺序。未完成记录应不能通过。
3. 优先补录 ID 1、4 的 QuaRawTime 15 列和校准后 10 列运动记录。每段约 36 秒，前 5 秒准备，整套多方向转动。用下面命令分别对同一次记录做两种选样，检查失败节点、批次、九参数和逐轴差。保持出厂 MAG 写入禁用。

~~~powershell
$out = Join-Path $PWD ('local\field-review-' + (Get-Date -Format yyyyMMdd-HHmmss-fff))
$tool = '.\build\release\bin\vdtool.exe'
& $tool mag-stride .\local\field\qua.vdr "$out\qua"
& $tool mag-stride .\local\field\after.vdr "$out\after"
.\scripts\compare.ps1 -Source $source -Recording .\local\field\qua.vdr
.\scripts\compare.ps1 -Source $source -Recording .\local\field\after.vdr
~~~

4. 再由现场操作员安排 GYR 动态多面、其他速度档和三档回退，复查异常检测与修复门限、版本读取、断连与真实界面操作。设备写入、修复下发、Reset 和恢复另行确认。本轮未验证这些实机路径。
