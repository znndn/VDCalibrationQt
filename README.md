# VDCalibrationQt

把 VDCalibrationTools 1229.2 的动捕出厂校准流程迁移到 Qt 6 Widgets / C++20。桌面程序默认未连接，从工具栏 **打开记录…** 或 **ACC 示例** 开始。算法用 Eigen 原生执行，日常回放无需 MATLAB。

- [VDSuitFull 单型号交付进度与实机验收计划](docs/FULL-DELIVERY.md)说明了各项功能的验证结果、与 MATLAB 的差异及下一轮测试的目的。
- [给 Gemini 的出厂 MAG 现场任务书](docs/GEMINI-FULL-MAG.md)只涉及节点 1、4 的单段采集、MATLAB 与 Qt 复算、出图和 GitHub 报告交接。
- 同事试用请看[三分钟演示](docs/DEMO.md)，本地 ZIP 的生成与验包命令见下文。
- [Full 最新复测与复现命令](docs/evidence/full-laptop-20261231.md)覆盖 24000、36000、手指时钟和磁检。三档联合开关时间修正均已通过同输入计算对照，24000 仍需补一段从首行起节点齐全的记录。原始反例见[早期复核](docs/evidence/verification-20261231.md)。
- [12 月 30 日实机验收](docs/ACCEPTANCE.md)包含 Full 双路径 MAG、失败轮次、已验证的数值误差及离线复现命令。出厂 MAG 仍禁止下发。
- 公司现场记录保留在[12 月 29 日交接](docs/HANDOFF.md)。[居家交接](docs/HANDOFF-HOME.md)单独列出离线结果、原版疑点和复测顺序。
- [迁移索引](docs/MAP.md)对应 GUIDE 回调、协议、算法与测试入口。
- [从翻面到九参数，读懂原版 MATLAB 算法](docs/MATLAB-ALGORITHMS.md)从实机操作和 Qt/C++ 视角解释 1229.2 的数据、识别与校准流程。

## 当前可用范围

| 入口 | 用途与边界 |
| --- | --- |
| VDCalibrationQt | 支持节点选择、采集进度、检测评级、拟合参数表、结果曲线、MAG 双路径对照。按原始批次复算、导出报告、导入和导出兼容 MAT。回放禁止下发。 |
| vdtool | 生成合成记录、回放、MAG 双路径诊断、比较 MATLAB 输出。另有 params、convert 等本地互转命令。 |
| 常规开发版 | 提供串口工作线程、分组协议、异步录制、备份和写入预览。现场独立工具 vdrecord 仅用于人工确认后的 Full 只读采集，离线测试不调用它。 |
| 离线试用版 | 单独编译，禁用搜索和连接串口，不构建 vdrecord，不加载本地协议进行解码，不保存本机电机速度。 |

算法包括 ACC 多面、MAG、静止及多速度 GYR、时间比例、电机速度、姿态误差、基础与动静态检测、二次校准。**出厂 MAG 仍禁止写入**。原版用 10 列选样、15 列求解，按布局选样只用于诊断。电机公式保留原版固定 3600°，非 10 圈或圈数缺失的速度不作为实测值，三档不全时整组回退默认速度。

## 构建与测试

Windows x64、MSVC x64、Windows SDK、CMake 3.25+（预设格式 v6）、Ninja、Qt 6.5+ 的 MSVC 套件，需 Widgets、Concurrent、SerialPort 和 Network。部署用同一套件的 windeployqt。公司预设为 Qt 6.9.3 / MSVC 2022。不要混用 MinGW Qt 和 MSVC。

CMake 优先查找 Eigen3 3.4。无网络时可提前把 Eigen 3.4.0 解压到 build/deps/eigen-3.4.0，使其中包含 Eigen/Core。否则首次配置会按固定哈希下载头文件。

在仓库根目录用 PowerShell 7 执行。已有公司默认路径时可省略前两行，其他机器按本机实际目录设置，仅影响当前进程。

~~~powershell
$env:VD_QT_ROOT = 'C:\Qt\6.9.3\msvc2022_64'
$env:VD_VCVARS = 'C:\BuildTools\VS2022\VC\Auxiliary\Build\vcvars64.bat'
.\scripts\build.ps1 -Config Release -Reconfigure -SmokeTest -Deploy
ctest --test-dir build/release --output-on-failure --no-tests=error
~~~

常规输出在 build/release/bin。Debug 用同一脚本的 -Config Debug 和 build/debug。CTest 覆盖录制与异常退出、协议和参数计划、选样与求解、检测、MAT 往返、比较器、GUI 离屏回放。现场操作与隔离 MATLAB 对照均不在 CTest 中。

## 无硬件复算

每次使用新目录。示例使用非连续硬件 ID 1、4，报告保留原批次、时标、选样掩码、逐节点三轴输入、参数、校正值和残差。多段 GYR 另有分段表。单独的电机和姿态样例是合成信号。

~~~powershell
$bin = (Resolve-Path .\build\release\bin).Path
$run = Join-Path $PWD ('local\demo-' + (Get-Date -Format yyyyMMdd-HHmmss-fff))
& "$bin\vdtool.exe" example "$run\examples"
& "$bin\vdtool.exe" replay "$run\examples\acc.vdr" "$run\acc"
& "$bin\vdtool.exe" replay "$run\examples\gyroCombined.vdr" "$run\gyro"
& "$bin\vdtool.exe" combine "$run\two-speeds" --time "$run\examples\gyr8000.vdr" "$run\examples\gyr36000.vdr" "$run\examples\static.vdr"
& "$bin\vdtool.exe" mag-stride "$run\examples\mag.vdr" "$run\mag"
& "$bin\vdtool.exe" mag-stride "$run\examples\repairMag.vdr" "$run\repair"
& "$bin\vdtool.exe" export-recording "$run\examples\repairAcc.vdr" "$run\repairAcc.mat"
& "$bin\vdtool.exe" convert "$run\repairAcc.mat" "$run\roundtrip.vdr"
& "$bin\vdtool.exe" export-params "$run\acc.mat" "$run\examples\acc.vdr"
& "$bin\vdtool.exe" export-params "$run\combined.mat" --base "$run\acc.mat" "$run\examples\gyroCombined.vdr"
& "$bin\vdtool.exe" inspect-params "$run\combined.mat" 2
& "$bin\VDCalibrationQt.exe"
~~~

在界面打开 mag.vdr 或 repairMag.vdr，查看状态文字末尾的选样对照。点击“状态界面”可主动调出已有曲线。命令行 mag-stride 也可读取相应模式的 view 记录，目录必须尚不存在。masks.csv 的批号、行号从 1 开始，节点文件在两份掩码并集上列出模长残差及三轴校正值之差。求解失败会注明原因。命令行非零退出时应查阅诊断信息，即使留下了部分报告。回放成功只表明复算完成，不能据此判定参数可写。

`combine` 读取一个到四个不重复的 GYR 段，按 8000、24000、36000、静止顺序重建联合记录和报告。输出目录须尚不存在。加 `--time` 时每段入选时间先独立归零，再合并拟合。可用 `--motor 文件.mat 电机编号` 读取本地三档参数。缺档、圈数存疑或没有指定时整组使用默认值。混用机型、节点、采样率、不同设备标识、合成和非合成记录都会被拒绝。没有设备标识的旧记录只能在其他元数据上核对一致性。

也可重复提供 `--motor-run 记录.vdr`，逐档从节点 1 等单节点测速记录重算，不能与 `--motor` 混用。各份测速须来自同一电机、节点、原 GYR 参数和设备，且机型、频率与联合记录一致。少传一档时整组回退，重复档位或传入无效记录则拒绝。带时间修正时任一段入选样本的主机或传感器时间倒退都会停止整次拟合。现场录制会在记录目录保留 `clock-issues.txt`，列出出现回跳的原始行号。

### 与旧版 MAT 交换数据

导出的分块记录保留 `Param.MatNumber` 和 `SaveAllData_1…N`。Qt 的附加字段 `Param.VDQt` 记录节点、行掩码、帧尾、任务选项和每批行数、时刻。可选择“自动恢复 Qt 导出的记录”或使用上面的 `convert` 命令。MAT 保存解码后的矩阵，不保存串口收发字节。需要复查原始协议时保留源 VDR。

原版文件没有附加字段，需手动指定，例如 `vdtool convert old.mat 2 100 qua new.vdr`。机型为 0、2、3、4，布局为 before、after、qua。优先按相同主机时刻分批，时间不可靠或只有 10 列时逐行估算。原版文件缺失的批次、真实在线掩码和停止前尚未写出的尾块无法凭空还原。

当前支持小端 MAT v5、v6 和压缩 v7，限二维实数数组、字符、cell 和标量结构体。参数另存保留数值类别、逻辑类型、空单元格及中文。文件上限 512 MiB，单矩阵上限 6400 万元素。HDF5 v7.3 请在 MATLAB 中另存为 -v7。

`export-params` 按输入顺序把完整求解结果更新到新文件。`--base` 可继承同一设备的旧 MAT，GUI 也可选“追加本次参数到已有 MAT 副本…”。保留未选节点、未更新项和旧电机表。CanAll.node 和 need 反映最后一次操作，出厂 MAG 只存分析值并清空待写标志。修复增量、磁场布局诊断和未完成求解不生成出厂参数文件。带 VDQtOrigin 的参数将检查机型、设备和合成标记，旧文件无法验证缺失的来源信息。旧 MATLAB 的 `CanAll.need` 会被用于选择写入项目，合成文件只用于离线试验，不能作为生产参数。

## 现场操作

常规版首次使用前，在运行工具的 Windows 账号下执行 `.\scripts\provision.ps1`，默认读取下载目录中的已授权 1229.2 工程。协议配置受当前账号保护。仅给需要在现场重新部署的同事提供脚本，不能复制配置或密码。退出原工具的串口连接后，核对机型、控制器电源和配对状态。搜索并选中已确认的端口。按界面确认后连接，基础检测时保持静置。选择主体或手掌节点，读取参数并保留自动验证过的备份。

选出厂校准或检测任务后，默认在状态区显示原版文字。操作日志最新一条在最上方，接收统计在底部。ACC 按提示保持静止，等待当前点附近数据完成后再换面。动态 GYR 前 200 行用于估计波动，原版不检查绝对转速。先静止、再启转时可能混入低速行。本轮现场在夹具和操作规程允许下先匀速再采集，初始保持转轴和转速稳定，随后按提示换面，满 24 面自动结束。“请静止”是窗口稳定性判断。程序不控制电机。原版按角速度方向分簇，物理摆放次数与完成计数可能不同。低速混入时仅允许诊断。单独测电机速度仍按开始和结束各静置约两秒、中间转 10 圈的流程。测试工具 scripts/capture-full.ps1 需要人工指定已确认的 Full 端口和任务 MagPair、MagOnly、SixFaces 或 Gyr24000，不能当作自动测试。

写入、恢复和 Reset 必须有本次确认过的目标和可用的匹配备份。先核对预览中每一组的新旧量化值，再单独确认本次操作。错误后立即停止并核查备份、应答、读回和复测。回放、预览、未授权用户不能实写。手动备份与记录在用户文档的 VDCalibrationQt 子目录，现场脚本在 local 创建单独目录。

## 隔离 MATLAB 对照

如果只有新版 `VDWAP.m`，可在 `scripts/compare.ps1` 后加 `-VdwapFile <文件绝对路径>`，`-Source` 仍指向完整原工程。只对隔离副本替换该文件，`version.csv` 记录实际输入的 SHA-256，不能与实机端口选项连用。2026-12-31 的 X1 时钟对照见 [算法映射](docs/MAP.md#x1-时钟回绕)。

需 MATLAB（居家 R2025b，现场 R2020a），姿态用例依赖 quatmultiply、quatinv，基础检测用 kmeans。把新版原工程解压到仓库外或被忽略的 local 目录，Source 指向含 VDCalibrationTools.m、.fig、.mlappinstall 的工程根目录。数值对照不启动原 GUI，不访问设备。

~~~powershell
$source = (Resolve-Path '.\local\original\出厂校准Full+mHand20260717').Path
.\scripts\compare.ps1 -Source $source
# 复算一份已有的合成记录
.\scripts\compare.ps1 -Source $source -Recording "$run\examples\mag.vdr"
~~~

必要时加 -Matlab 指定 matlab.exe。脚本在 build/matlab 下创建独立目录，保留 reference.log，local/compare-* 下有 cpp、matlab、comparison.txt 和版本指纹。合成集检查选样、输入、参数、校正矩阵、五轮迭代、60 组 GYR 求解、三种检测、组帧、尾块、电机补偿、积分和姿态误差。5 圈奇点只记录现象。合成集还会再次启动隔离 MATLAB 校验 MAT 记录和参数双向往返，结果见 roundtrip/mat-check.log。

## 生成离线试用包

~~~powershell
.\scripts\build.ps1 -Config Release -OfflineOnly -Reconfigure -SmokeTest -Deploy
ctest --test-dir build/offline-release --output-on-failure --no-tests=error
.\scripts\package-offline.ps1
~~~

需要现场版时，先常规 Release 构建并部署，运行下列命令。两版均不会内置配置和真实数据。

~~~powershell
.\scripts\build.ps1 -Config Release -SmokeTest -Deploy
.\scripts\package.ps1 -Field
~~~

迁移工作区时，可给 `build.ps1` 添加 `-BuildSuffix laptop`，对应的测试目录为 `build/release-laptop` 或 `build/offline-release-laptop`。打包也要使用同一后缀，离线版用 `.\scripts\package.ps1 -BuildSuffix laptop`，现场版再加 `-Field`。

脚本按依赖拷贝 x64 Release 运行库，默认从 VD_VCVARS 对应安装目录寻找工具，也可显式提供 -CrtDir 和 -Dumpbin。Eigen 另装时提供 -Eigen 指向含许可文件的源码目录。Qt 6.9.3 的许可文本初次打包下载后按哈希验证，可预先放在 build/deps/qt-licenses。解压到新目录，缩减 PATH，测试 Windows 与 offscreen 平台、12 份 GUI 回放、命令行和 GUI 的报告一致性及 MAT 导入导出。验包通过后在 dist 下保留独立目录、ZIP 和 SHA-256。不要打包整个构建目录。

现场数据、日志、凭据、配置、MATLAB 原工程及构建产物均留在本地。提交前检查 git status 与暂存内容。
