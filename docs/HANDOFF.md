# 交接记录

基线 de50f28，feature/vd-calibration。私有 origin 已核对。原 Debug 冒烟通过，基线 CTest 为 0。
第一阶段 ad84b73。已用独立 MATLAB 进程实测 Full 60 Hz 全套，备份及短记录见 local/probe-20261229-164223。首次 ACC 只完成一面后断流，已释放 COM3 给原工具。不得自动重连。
第二阶段可运行 build/debug/bin/vdtool.exe example build/new-case，随后 scripts/reference.ps1 -InputDir build/new-case。Qt 记录菜单提供离线示例和报告。
本地数据放 local，原工程、串口记录和真实参数均不入库。
