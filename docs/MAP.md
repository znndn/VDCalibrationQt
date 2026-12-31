# 原版入口与迁移索引

Run_VDCalibrationTools → startup（根目录优先于 FunctionBase）→ VDCalibrationTools 与 fig。
VDWAP 自己 BindCOMMoudle 使用 serial，独立 VDCOMMoudle 类不是此回调实际接收实例。

|回调或文件|数据与限制|
|---|---|
|COM_connect、start_button、VDWAP|Full 2、mHandPro 3、X1 4。1、2 模式每节点 10 列，3、4 用 15 列，二次用校准后。|
|get_acc、is_still_15、DetectorMultFace|首 200 行可超出，按批末判面、按批计数，最后一面完成批不入选。|
|stop_data_button、Orthogonal|scripts/reference.ps1 在独立目录提取原 ACC、MAG 求解段。|
|get_gyrWithSpeed、Still、GYRCalibrationFunction[WithSpeed]|分段时间归零，三个速度齐全才用实测。|
|MotorStopButton、getMotorSpeed、GYRCalibrationError|核对固定 3600 和第 10、end-10 行。|
|get_mag、三个 RepairButton|区分 10 与 15 列。所有修复结果只能经写入预览。|
|read_calibration、write_CanAll_mini|分组保留参数，受保护下发。|
|SaveDataButton、loadSaveAllData|原版关闭收集后下一次有数据才补存尾块。|

ACC 阅读路线从 CalibrationPanel::accButton 到 Workbench::action、calculate、analyze，断点设在 Selector::add、still、takeFace，看 history、sigma、out.counts、out.mask，再看 samples、sphere、ellipsoid 的 step、b、f.iterations。Fit::params 按偏置、对角、12/13/23 排列。showResults 显示结果。tests/fit.cpp 验证非零交叉项、批次和独立方向。
新版只按 CanAll.node 遍历下发，本项目按所选和已备份节点求交，组中其余成员保持原值。X1 身体时钟改用 (2^32−1)/36，手套仍 /100。Full 的 Connect 不再主动设置 DeviceVersion，Qt 仍检查原始握手类型，电压取字节 13、14。新版 fig 1229.2 开放类型 0 为 X1 Link，VDWAP 仍称 VDSuit，身体 0–16，单项写改走 X1 掩码。Mini Flex 和 Mini Core 仍标不可用。新包 AcosAngle 对余弦做上下限保护，Orthogonal 的方阵阶数用 size(C,1)。getMotorSpeed 仍固定 3600°。
Protocol 的 Parser、Decoder、Device 负责分帧、分组、连接和采集。Parameters 的 Group、changes、commitPlan 负责量化、差异和带读回的执行。Motion 的 motor、angleError、combineGyro 对应电机、姿态和多段联合校准。测试见 tests/protocol、parameters、motion.cpp。

## 机型扩展与 Full 回归

`src/core/DeviceLayout.h` 集中定义可寻址校准组、左右掌、手指范围和通信端点。Full 用 17 个组和 10 个指端，共 27 个节点。连接前检查机型是否已登记。新增机型需保留旧记录的机型编号，并核对协议分帧、时钟、参数分组、MAT 和回放测试。当前布局最多支持 31 个节点，超过此范围时需同时扩展掩码和记录格式。登记布局本身不表示设备已适配。

`scripts/reference.ps1 -FullStream` 核对接收字节与 MATLAB 解码。`scripts/compare.ps1 -FullStartup` 对照整段保留的初始化缺节点记录。手指时间倒退的记录使用 `-FullClock` 核对原版时间比例。`vdtool replay-full-wire` 只重建可核验的诊断副本。正式联合仍使用 `combine`。详见[复现命令](evidence/full-laptop-20261231.md)。

## 界面与实机断点

|MATLAB 入口|Qt 实现和入口|回归及边界|
|---|---|---|
|info_text、tip_edit、show_edit|Selector::consume、takeFace，Workbench::start、showResults，MainWindow::appendTipLog，core/Feedback.cpp|feedback、replay_*。状态文字优先，按需查看曲线，日志最新在前。|
|startDetectButton、cc_bad_mini|基础检测 → Device::backup、parameterGrades、diagnose、detectionText|diagnostics、feedback。Full 原始数据、静态评级和偏置已做同记录对照。读参失败会保留原始检测并提示。|
|StatusPropertyButton、DynamicPropertyButton、三项 RepairButton|设备检测 → Workbench::start，Selector、diagnose、fitOffset、gyro|六面实测 299 行。MAG 动态评级借用修复记录。二次校准无自动写入。|
|get_mag、stop_data_button|磁感应 → analyze、compareMagStride、writeMagComparison|mag_stride、replay_mag。出厂原版和按布局路径分别对照 MATLAB，禁止实写。|
|get_gyrWithSpeed、DetectorMultFace|角速度 → Selector::takeFace，vdtool gyr-selection，Analysis::checkDynamicSpeed|feedback、motion、legacy。按首节点判面。低速行统计不改变选样，用于拦截可能混入停转数据的下发。|
|write_CanAll_mini、Reset|Workbench::showPlan → merge → changes → Plan::preview → Device::apply → commitPlan|parameters 模拟分组、应答、失败、读回。真实写入未验。|

跟踪 ACC 时，在 showPlan 观察 selected、targets、fields 和 proposed。到 changes 检查每组双手展开、未选成员的 current 与 next、四舍五入后的字段。Plan::preview 的差异才是设备将接收的量化值。离线基准为单位矩阵，不能代替现场备份。

## X1 时钟回绕

2026-12-31 收到的 `VDWAP.m` 相对 1229.2 仅在 `ReadDataQuatRawTimsX1` 的身体、右手和左手三处把 `sum(dfTime)` 改为 `sum(dfTime,1)`。输入为一行多节点时，旧语句把列合成一个布尔值，用它索引节点列表只会更新首列的累计偏移。Qt 的 `Decoder::unwrap` 对每个硬件 ID 分别判断，当前批所有行都与上一批的末值比较，同一节点在一批中最多累加一个周期。

在 `test_protocol` 和 `vdtool example` 中，首列不回绕，其他列依次在单行批、两行批中回绕，再取后续批检查偏移是否保留。用相同的 `stream0_2_1`（X1 Link）和 `stream4_2_1`（DreamsCapX1）合成字节分别调用原始读函数，旧文件（SHA-256 前缀 `b4ae3ca9a636c420`）在输出第 3 行第 11 列开始偏离，身体 ID 0 多加 119.304647 秒，X1 的 ID 5、8 各多加 42.949673 秒。新文件（`c49f828efafc1017`）与 Qt 两组 1280、2330 个元素的最大绝对误差均为 0。完整隔离对照 151/151 通过，MAT 文件往返通过。这些是合成包验证，X1 真机仍待验。

Full 使用独立的 `ReadDataQuatRawTimsVDSuitFull`，其列求和原本已指定维度，手指时钟补偿另受同批掌根回绕的条件限制。不能把 X1 结论外推到 Full。

新增 Full 合成用例后共 152/152 通过。见 [12 月 31 日 Full 时间回跳与差异](evidence/verification-20261231.md)。在 `checkClocks` 可查看原始和入选行的首个回跳，在 `combineGyro` 可查看启用时间修正时的拦截。

## 前端 UI 与绘图组件（`feature/vd-calibration-ui`）

未改动 `src/algo/`、`src/protocol/` 或 `src/core/`，仅通过纯 Qt 6 Widgets / `QPainter` / Eigen 3.4 新增白底浅色主题与 MATLAB 对齐的绘图交互（零新增 Qt 模块依赖，保持 `scripts/package.ps1` 与离屏测试兼容）：

| 组件 | 职责 |
| --- | --- |
| `src/ui/Theme.{h,cpp}` | 强制浅色/白底主题（无深色入口）、MATLAB 语义按钮色（`Reset`/修复红、盒子/体操青绿、清除接收青/粉、暂停激活绿）、默认曲线色序、`getPlotNum` 子图排布与纯 `QPainter` 图标 |
| `src/ui/BodyTopologyWidget.{h,cpp}` | 复刻 `plot_mini.m` 与 `plot_mHandPro.m` 多边形解剖体块、在线圆点（绿/红）、选中/未选/下降/异常着色、双遍 ID 标签与点击联动节点选择 |
| `src/ui/Plot2DWidget.{h,cpp}` | Min-Max 保峰降采样、自适应刻度网格、可选 `'-*'` 标记、水平参考线（`mean±2σ` / `0.03 rad/s`）、竖线标注（分歧行/启停区间）、`优异/一般/差` 阈值色带、点击图例显隐、十字光标读值、缩放/平移/复位与 24/6 面 `DetectorMultFace` 网格模式 |
| `src/ui/Plot3DWidget.{h,cpp}` | Eigen 3.4 软渲染 `plot3`/`scatter3`、`view([1,1,1])` 默认视角、三维坐标框与网格、参考球线框、拖拽旋转/滚轮缩放/Shift 或右键平移/双击复位 |
| `src/ui/FigureGridWidget.{h,cpp}` | `getPlotNum(N)` 多子图面板、内联图例、点击子图放大与上/下切换、弹出独立窗口 |
| `src/ui/ResultViewAdapter.{h,cpp}` | 只读适配层，按 `Session`/`Analysis` 构建 `DataView`、校准模长/3D/`2×3` 比例正交、`gyroCombined` 分段与时间对比、`basic`/`detectStatic`/`detectDynamic` 检测曲线、`motor` `2×1` 转速带、MAG 双路径对照、门禁徽章与拟合参数表 |
