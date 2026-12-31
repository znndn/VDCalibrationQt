# 现场交接

## 2026-12-31

当前分支 `feature/vd-calibration`。截至本次核对，origin 为公开仓库，仅提交代码、合成测试和脱敏摘要。所有现场数据、备份及 MATLAB 副本留在忽略目录。

先看 [Full 复测及复现命令](evidence/full-laptop-20261231.md)。新机器使用独立构建目录，运行 `ctest --test-dir build/release-laptop --output-on-failure`。N007 可作为 36000 候选，N009 仅用于保留缺节点开头的 24000 诊断。下次先确认设备和参数基线，补录完整 24000，再采出厂 MAG。保留 R001 和 R007 作[时钟反例](evidence/verification-20261231.md)。实机写入、恢复、清空、Reset 仍须逐次单独确认。

## 2026-12-29 阶段版

开发分支 feature/vd-calibration，私有 origin 已核对。基线 de50f28，保留了中途的 be84b5c。以新版“出厂校准Full+mHand20260717”（fig 1229.2）为准。此次未写入、未 Reset、未恢复参数。COM3 已释放，当前只做离线工作。

## 下次从这里继续

1. git status -sb，确认分支与本地改动。运行 ctest --test-dir build/release --output-on-failure --no-tests=error。缺构建目录时按 README 重建。
2. 先跑 .\scripts\compare.ps1，验证合成数据和 MATLAB 路径。带回经批准的记录后，可跑 .\scripts\compare.ps1 -Recording local/acc-20261229-181558/qua.vdr。未授权转移现场记录时，只跑合成用例。
3. 明天优先补 MAG。再次核对设备、电量、线缆、端口及原工具已断开。操作员确认就绪后才现场采集。两段均选非连续 ID 1、4，整套改变朝向，覆盖多个方向。每段约 36 秒，前 5 秒准备，按提示开始和结束。不用电机。前一段 QuaRawTime 15 列，后一段校准后 10 列。原工具出厂 get_mag 以 10 列筛选，求解取 15 列。比较掩码、九参数与逐轴残差，差异未决时保留出厂 MAG 写入禁用。
4. 接着验证 GYR 动态多面、其他速度档与实测速度回退、异常检测和修复阈值、连接中断、版本读取及真实 UI 流程。电机由操作员控制。未取得本次明确确认，禁止写入、修复下发、清空、Reset 或恢复。真机验收另行安排。
5. 记录有实际时间与批次。原 MATLAB 的半帧清空只在核对原版录制时复现。Qt 新增后台写盘队列后尚未再次上机，应重点观察帧序缺口和队列峰值。

## 本地证据

现场资料均在 local，默认不随 Git 或试用包分发。

|相对目录|内容|
|---|---|
|probe-20261229-164223|原 MATLAB Full 初始 Raw/Time 备份 backup.mat 与三模式短记录|
|acc-20261229-181558|有效 24 面，qua.vdr、原始 selected.mat、27 组参数及收发日志|
|compare-20261229-181913-457|ACC 的 cpp、matlab 和 comparison.txt，82 项通过|
|static-20261229-164320、compare-20261229-182950-220|静止 GYR，2088 行入选 1000 行，55 项通过|
|motor-20261229-180544、compare-20261229-183353-004|01 电机 24000 档，10 圈，有效。后者是姿态误差对照|
|qt-20261229-1826|Qt 原生只读，original.vdbackup 及 before、after、qua.vdr 各 242 行|
|compare-20261229-183112-013|合成对照，64 项通过，包括 11 组指令、分块尾块和联合 GYR|
|mag-20261229-165211|静置记录，缺运动，不能用于磁场标定|
|motor-20261229-165802|8000 档约 1771°，不纳入实测速度|
|acc-20261229-164409、acc-20261229-181029|一面与十面中断记录，仅作异常测试|

## 里程碑

- ad84b73 建立会话录制与参考导出。e3b882b 实现离线计算与 MATLAB 对照。
- 08abdcd 切到新版协议与电机分析。bfcf534 接通 Qt 串口工作线程、权限和备份写入预览。
- 1a78826 开放新版 X1 Link，补齐组应答校验、诊断、修复及 MAT 互转。Full v3 的 Raw/Time 应答按还原数据校验，5/8 组 D3 外层少报 10 字节，特例限于对应地址、指令、长度与校验全部匹配。
- 本阶段补了多段 GYR 可重放记录、读写组帧逐字节比对、异步录制、压力测试与部署后离屏插件。保留 wincrypt.h 前注释，避免格式化时排到 windows.h 前面。

## 2026-12-30 实机验证推进与修改说明（供后续接手）

- **当前分支与基线**：`calibration_algorithm_verification`（快进同步至 `origin/feature/vd-calibration`）；脱敏公开证据统一归档于 [docs/evidence/](evidence/README.md)，本地原始记录仅留存在忽略目录 `local/`。
- **本轮代码修改清单**：
  1. `src/protocol/Device.cpp`（`Device::versions()`）：修复实机 P0 暴露的 `0xf1` 超时问题，对齐原版 `VDWAP::ReadVersionVDSuitFull` 的 `0x25 → 0xf7 → 200 ms → 明文 0xf1` 流程；并实机确认 `0x25` 后 `0x80` 不会恢复扰码模式（导致紧接着的 `static-qt` 收到明文空 `0xc7` 帧且 `0xd1` 无应答），与原版 `"版本读取结束,请重启控制器再进行后面操作"` 完全一致。已移除无效 `0x80` 恢复，保留 `coded[255] = false` 并置 `blocked = true` 提示重启控制器。复测 3 次均 17/17 节点通过（身体 FW 4.2，手套根 5/8 FW 3.3）。
  2. `src/record.cpp`：保持严格**只读**，扩展 `--versions`、`--static`、`--acc`、`--gyr-8000` / `--gyr-24000` / `--gyr-36000`、`--motor SPEED --node N --circles C --motor-id M`、`--detect-dynamic [--nodes ...]`。
  3. `src/writetest.cpp`（新增独立目标 `vdwritetest`，仅非 `VD_OFFLINE_ONLY` 构建）：受控 `±1 LSB` 可逆探针闭环工具（`preview` 零写入并生成独立令牌 → `apply` 校验+写+读回+`retest` → 重启后只读 `verify` → 独立恢复令牌 `restore` → 最终基线校验）。
  4. `scripts/field-guide.ps1`（新增 WinForms 图形界面实机向导；已将 `versions` 移至 `P5` 并增加「拔插 USB + 重启控制器」防呆弹窗）与 `scripts/summarize-evidence.py`（脱敏证据生成脚本，兼容 UTF-16）。
  5. `CMakeLists.txt`：注册 `vdwritetest` 构建目标；未修改 `src/ui/` 或任何校准算法与现有防护门禁。
- **已完成实机项**：
  - `P0 · 0xf1` 版本读取：3 次均 17/17 通过（身体 FW 4.2 / 手套根 5、8 FW 3.3）；并实证 `0x25` 明文模式驻留接收器侧，**必须同时拔插 USB 线/接收器并断电重启控制器**才能恢复。
  - `P1 · static`（Qt 原生，`static-qt-20261230-180112-052`）：完整 1219 帧 **82/82 PASS**（最大 `2.9976e-15`，**0 LSB**），前 5 帧残缺启动帧（`0x1fedf`）被门禁正确拦下禁写；跨日物理指标与 12-29 MATLAB 高度一致。
  - `P1 · acc`（Qt 原生，`acc-qt-20261230-180325-657`）：11019 行 / 24 面 **109/109 PASS**（最大 `2.84217e-14 m/s²`，**0 LSB**，安全裕量 `5.34e7×`），跨回绕身体 1 次 / 手套 4 次且 0 回退；跨日校正后 RMSE `[0.0140, 0.0158]` vs 12-29 MATLAB `[0.0116, 0.0126] m/s²`，`max|Δdiag|` 均值 `0.00019`。
  - `P2 · gyr24000`（`gyr24k-clean-20261230-180746-535`）：7396 行 / 34 方向选样核对 **2/2 PASS（误差 0）**。查明即使结束前不关电机，初始化结束到电机转起来之间的 ~1.3 s 仍会吸入 **74 行低速数据**（门禁已拦截禁下发）。已更新向导文案：干净动态 GYR 应**先让电机保持单一朝向匀速稳态运行，再点开始**。
- **下一步现场待执行（已具备电机夹具，8000/24000/36000 可跑 10 圈）**：
  - P2：先稳态转动再点开始的干净 `gyr24000` / `gyr8000` / `gyr36000` + Qt 原生 10 圈电机（24000 / 8000 / 36000）→ 真实 `gyroCombined`；
  - P3：经操作员逐次明确确认后执行 `±1 LSB` 写入→自动读回→断电重启复验→恢复原始备份→最终基线校验（先 ID 1 身体节点，可选再测 ID 5 六节点组）；
  - P4：远离金属独立 `detectDynamic`（15 s）。
  - 非 Full 机型（`mHandPro`、`DreamsCapX1`、`VDSuit`/`X1 Link`）现场暂未确认有硬件，保持列为待验。
- **今晚/明日接手速查**：
  - 截至 `18:28`，全部 **8 份** `original.vdbackup` SHA-256 一致（`46A930E5...6778B9`），**0 次参数写入**；
  - `18:16:39 / 18:16:53 / 18:18:17` 三次 `0x80` 握手无应答（请明日先检查电池电量、控制器电源与 USB 接收器）；
  - 明日直接启动最新向导 `powershell -NoProfile -STA -ExecutionPolicy Bypass -File .\scripts\field-guide.ps1` 继续 P2 → P3 → P4；注意 `versions`（`P5`）已通过 17/17 无需重复点击，若点击则测完必须**拔插 USB 接收器 + 重启控制器 5–10 秒**；
  - `scripts/reference.ps1` 默认 `-Source` 在 Windows PowerShell 5.1（无 BOM）下中文路径会被按 GBK 解码，直接调用 `compare.ps1` / `reference.ps1` 时请显式传 `-Source`。

## 2026-12-31 只读现场采样收尾（供后续离线双算接手）

- **状态**：同一台 `VDSuitFull v3 / 60 Hz` 的 **8 / 8 推荐原始输入已全部齐备**（历史复用 `gyr8000` / `gyr24000` + 本轮新采 `static` / `gyr36000` / `motor8000` / `motor24000` / `motor36000` / `detectDynamic`），详见脱敏归档 [docs/evidence/field-session-20261231.md](evidence/field-session-20261231.md) 及本地交接包 `local/field-sessions/20261231-090255-912/HANDOFF.md`。
- **关键确认**：三档电机 10 圈均为目测参照物（误差不超过 `1/5` 圈）、顺时针、无异常；`R015` 动态磁检距离无法判断、已尽量远离电子设备（两节点均正常，暂不标为穿戴验证）；操作员反馈 `detectDynamic` 10 s 有效转动偏短（未改代码/门限）。
- **安全状态**：本轮采集 **0 次参数写入 / Reset / 恢复 / `0xf1` 读取**，`COM3` 已释放；所有 27 节点备份 SHA-256 均为 `46A930E5...6778B9`，节点 `1` 与节点 `4` 分组备份均与基线一致。
- **下一步**：对上述 8 份原始候选执行 MATLAB R2020a 同输入双算、`0 LSB` 量化核验与三档 `gyroCombined`（实测速度 vs 默认回退）；之后再单独确认并执行 `vdwritetest` 受控 `±1 LSB` 写入/读回/重启/恢复闭环。

## 2026-12-31 UI 重构（分支 `feature/vd-calibration-ui`）

- 基于 `d5975b3` 独立建分支 `feature/vd-calibration-ui`（未改动 `feature/vd-calibration`）；采用纯 Qt 6 Widgets + `QPainter` + Eigen 3.4 零新增依赖方案，强制浅色/白底主题（无深色入口）。
- 未修改 `src/algo/`、`src/protocol/`、`src/core/`；所有安全门禁（出厂 MAG 禁写、动态 GYR 低速拦截、电机非 10 圈拒收、缺帧与时钟回跳拦截、无隐式直写）原样保留。
- 新增 `Theme`、`BodyTopologyWidget`、`Plot2DWidget`、`Plot3DWidget`、`FigureGridWidget`、`ResultViewAdapter` 并接入 `PlaceholderCanvas` / `MainWindow` / `Workbench` / `NodeSelectionPanel` / `DataViewPanel` / `main.cpp`。
- 常规 Release 与 `-DVD_OFFLINE_ONLY=ON` 离线 Release 均已完成构建、部署与全量 CTest（各 24/24 PASS），`--smoke-test` 与离屏回放全部通过。
