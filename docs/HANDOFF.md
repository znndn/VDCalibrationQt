# 交接记录

基线 de50f28，feature/vd-calibration。私有 origin 已核对。原 Debug 冒烟通过，基线 CTest 为 0。
第一阶段 ad84b73。已用独立 MATLAB 进程实测 Full 60 Hz 全套，备份及短记录见 local/probe-20261229-164223。首次 ACC 只完成一面后断流，已释放 COM3 给原工具。不得自动重连。
第二阶段可运行 build/debug/bin/vdtool.exe example build/new-case，随后 scripts/reference.ps1 -InputDir build/new-case。Qt 记录菜单提供离线示例和报告。
本地数据放 local，原工程、串口记录和真实参数均不入库。
第三阶段基准切换为 Downloads/出厂校准Full+mHand20260717。scripts/reference.ps1 从配套 mlappinstall 仅提取 FunctionBase 必需依赖。Release 8 项通过。运行 scripts/provision.ps1 在当前账户生成受 Windows 保护的协议配置，拉代码做合成回放不需要它。
8000/ID01 录制约 1771°，按异常样本保留。待用户确认恢复现场后使用 24000/10 圈；本次没有写设备。
实机入口已接至 Workbench。连接在后台线程执行，需按设备信息确认，采集写入 Documents/VDCalibrationQt。下发默认预览，先备份，实机未写。Windows SDK 的 wincrypt.h 依赖 windows.h，保留二者之间的注释以防格式化重排。
