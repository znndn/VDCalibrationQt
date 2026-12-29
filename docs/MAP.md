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
