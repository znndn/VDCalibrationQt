# 交接记录

基线 de50f28，feature/vd-calibration。私有 origin 已核对。原 Debug 冒烟通过，基线 CTest 为 0。
第一阶段 ad84b73。已用独立 MATLAB 进程实测 Full 60 Hz 全套，备份及短记录见 local/probe-20261229-164223。首次 ACC 只完成一面后断流，已释放 COM3 给原工具。不得自动重连。
第二阶段可运行 build/debug/bin/vdtool.exe example build/new-case，随后 scripts/reference.ps1 -InputDir build/new-case。Qt 记录菜单提供离线示例和报告。
本地数据放 local，原工程、串口记录和真实参数均不入库。
第三阶段基准切换为 Downloads/出厂校准Full+mHand20260717。scripts/reference.ps1 从配套 mlappinstall 仅提取 FunctionBase 必需依赖。Release 8 项通过。运行 scripts/provision.ps1 在当前账户生成受 Windows 保护的协议配置，拉代码做合成回放不需要它。
8000/ID01 录制约 1771°，按异常样本保留。待用户确认恢复现场后使用 24000/10 圈；本次没有写设备。
实机入口已接至 Workbench。连接在后台线程执行，需按设备信息确认，采集写入 Documents/VDCalibrationQt。下发默认预览，先备份，实机未写。Windows SDK 的 wincrypt.h 依赖 windows.h，保留二者之间的注释以防格式化重排。
第四阶段以新版 1229.2 为准，已补诊断、修复、MAT 互转、X1 Link、独立只读 vdrecord，以及 scripts/compare.ps1。Release 冒烟及 10 项 CTest 通过。
- local/acc-20261229-181558/qua.vdr 已采满 24 面。10125 行，2264 行入选，27 节点，82 份比较通过。运行 .\scripts\compare.ps1 -Recording local/acc-20261229-181558/qua.vdr。
- local/motor-20261229-180544/qua.vdr 电机 01，24000 档，用户确认 10 圈。速度 0.5190214003 rad/s，比例 0.998176294，误差 8.94225°。
- local/qt-20261229-1826 下 Qt 原生 Full 三种模式各 242 行，before 缺 6 帧，另两种无序号缺口。原生备份与 MATLAB 共 783 个字段完全一致。Full v3 应答在还原后校验，5/8 的 D3 外层 0x14 与实际长度不符，已按实测加特例和测试。
- 设备已释放，全程没有写入。后续继续离线对照、套件验证与打包。
