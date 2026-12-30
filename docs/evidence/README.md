# 实机验证证据归档（公开脱敏版）

> [!CAUTION]
> 本目录仅包含**脱敏后的数值对照摘要、量化 LSB 校验结论、采集健康统计与复现方法**。不包含任何密码、凭据、DPAPI 配置、真实设备序列号、`*.vdbackup` 参数备份、`*.vdr` / `*.mat` / `wire.tsv` 原始采集文件。

## 1. 被测环境与对照基准

- **基线提交**：`feature/vd-calibration`（起步 `577cb3d` / `9d510e9`）
- **原版 MATLAB 参考工程**：出厂校准 `Full+mHand20260717`（界面 `1229.2`），隔离副本运行于 `MATLAB 9.8.0.1323502 (R2020a)`
- **实机设备配置**：`VDSuitFull` 协议 `v3`，`60 Hz`，27 节点（ID `0–26`；序列号已脱敏）
- **重构工具链**：Windows x64 / MSVC 2022 / Qt 6.9.3 / Eigen 3.4.0 / C++20
- **写前备份基线**：截至 `2026-12-30 16:38 +08:00` 的 6 份 `original.vdbackup` 哈希完全一致（SHA-256 `46A930E5B57DFD3424646DAB0A78EA81B4A3B5D044DBC072398E39A70D6778B9`），说明此前**未对设备执行过任何参数写入、Reset 或恢复**。

## 2. 目录内容（可直接审阅与复用）

| 文件 | 内容 |
| --- | --- |
| [`summary.csv`](summary.csv) / [`summary.json`](summary.json) | 全部实机对照用例的节点范围、行数/批次数、面数/入选行数、通过矩阵数、最大绝对误差、量化 LSB 结论、采集健康统计与本地 VDR 文件 SHA-256 前 16 位 |
| [`quantization-lsb.csv`](quantization-lsb.csv) | 实机拟合参数与原版 MATLAB R2020a 的 **量化后 LSB 差异数学证明**（`round(v × 1e4)` / `round(t × 1e9)`），含距最近半 LSB 边界的距离与安全裕量 |
| [`comparisons/*.txt`](comparisons/) | 每项用例的逐矩阵 `comparison.txt` 原始比对输出（仅含矩阵名、元素数、最大绝对误差、位置、RMSE 与 `PASS`） |
| [`comparisons/synthetic-suite-149.txt`](comparisons/synthetic-suite-149.txt) | 149 矩阵合成全量对照（含 60 组 GYR 网格、11 组指令组帧、分块尾块、电机补偿与诊断边界） |
| [`gyr24000-152428-directions.csv`](gyr24000-152428-directions.csv) | 实机 27 节点 `gyr24000` 选样方向统计（单位方向向量、批数、低速批数、角速度范围；用于复盘 256 行停机低速行混入问题） |

## 3. 已验 / 仅离线 / 待现场验证边界

- **真机已验（同输入离线双算，VDSuitFull v3，60 Hz）**：
  - 协议解码与 32 位时钟回绕（`gyr-20261230-152428-090` 连续 326.92 s：身体时钟跨回绕 2 次、手套时钟跨回绕 7 次，0 回退、0 CRC 错误、0 缺帧、录制队列峰值 2 批）。
  - 基础检测（55/55，`max=0`）、静态检测（55/55，`2.93e-14 AD`）、动态 MAG 检测（5/5，`7.50e-14 G`，借用盒子转动记录）。
  - 修复 ACC（109/109，`8.88e-16 m/s²`，`0 LSB`）、修复 GYR（82/82，`4.34e-18 rad/s`，`0 LSB`）、修复 MAG 10 列（9/9，`1.11e-16`，`0 LSB`）。
  - 出厂 ACC 24 面（109/109，`6.22e-14 m/s²`，`0 LSB`，源为 MATLAB 采集）、静止 GYR + 时间比例（82/82，`4.00e-15`，`0 LSB`，源为 MATLAB 采集）、电机 24000 档 10 圈与姿态误差（4/4 与 2/2，源为 MATLAB 采集）。
  - 出厂 MAG 15 列双路径诊断（3 组实机 `1003`/`1005`/`100919-511`，失效轮次逐项一致，可解节点 `0 LSB`；**按门禁保持禁写**）。
  - 动态 GYR24000（`152428`：109/109，`4.88e-15`，`0 LSB`；混入 256 行 `<= 0.03 rad/s` 低速行，**门禁正确拦下，仅供诊断禁下发**）。
- **仅离线 / 合成**：
  - 149 矩阵合成套件（含 `gyroCombined` 60 组配置、分块尾块、非 Full 机型内存组帧/解码、5 圈电机奇异点拒收、参数写入/回读/中断状态机 `test_parameters`）。
- **待现场验证（待本轮实机测试补充或硬件条件具备后执行）**：
  - Full `0xf1` 固件/硬件版本读取；
  - Qt 原生 `static` / `acc` 采集与独立物理指标区间对比；
  - 无停机低速行的干净 `gyr8000` / `gyr24000` / `gyr36000` 及真实 `gyroCombined`（含 `--time` 与实测/默认速度回退）；
  - 电机 `8000` / `24000` / `36000`（10 圈，Qt 原生）；
  - 受控 `±1 LSB` 写入 → 自动读回 → 控制器断电重启复验 → 恢复原始备份闭环；
  - 穿戴/远离金属环境的独立 `detectDynamic`；
  - 非 Full 机型（`mHandPro`、`DreamsCapX1`、`VDSuit`/`X1 Link`）与协议 v0/v1。

## 4. 如何复现

### 4.1 无需硬件（任何人均可立即复跑）

~~~powershell
# 构建与单元测试
.\scripts\build.ps1 -Config Release -Reconfigure -SmokeTest -Deploy
ctest --test-dir build/release --output-on-failure --no-tests=error

# 生成合成记录并做离线复算
$bin = (Resolve-Path .\build\release\bin).Path
$run = Join-Path $PWD ('local\repro-' + (Get-Date -Format yyyyMMdd-HHmmss-fff))
& "$bin\vdtool.exe" example "$run\examples"
& "$bin\vdtool.exe" replay "$run\examples\acc.vdr" "$run\acc"
& "$bin\vdtool.exe" mag-stride "$run\examples\mag.vdr" "$run\mag"

# 若本机装有 MATLAB 且具备授权的原版工程隔离副本：
.\scripts\compare.ps1 -Source "<原版工程根目录>"
~~~

### 4.2 拥有授权本地实机记录时的复跑

核对本地 VDR 文件的 SHA-256 前 16 位与 `summary.csv` 的 `vdr_sha256_16` 一致后，运行：

~~~powershell
.\scripts\compare.ps1 -Recording local/acc-20261229-181558/qua.vdr
.\scripts\compare.ps1 -Recording local/static-20261229-164320/qua.vdr
.\scripts\compare.ps1 -Recording local/motor-20261229-180544/qua.vdr
.\scripts\compare.ps1 -Recording local/motor-20261229-180544/qua.vdr -Task angle
.\scripts\compare.ps1 -Recording local/mag-20261230-1005/after.vdr
.\scripts\compare.ps1 -Recording local/mag-20261230-1005/after.vdr -Task detectDynamic
.\scripts\compare.ps1 -Recording local/six-20261230-150848-926/before.vdr
.\scripts\compare.ps1 -Recording local/six-20261230-150848-926/after.vdr -Task detectStatic
.\scripts\compare.ps1 -Recording local/six-20261230-150848-926/after.vdr -Task repairAcc
.\scripts\compare.ps1 -Recording local/six-20261230-150848-926/after.vdr -Task repairGyr
.\scripts\compare.ps1 -Recording local/gyr-20261230-152428-090/qua.vdr
.\scripts\compare.ps1 -Recording local/gyr-20261230-152428-090/qua.vdr -GyrSelection -Task gyr24000
.\scripts\compare.ps1 -Recording local/mag-20261230-100919-511/qua.vdr -MagStride
~~~

### 4.3 启动图形界面实机验证向导

~~~powershell
powershell -ExecutionPolicy Bypass -File .\scripts\field-guide.ps1
~~~

向导界面自动检测 XR21V1410 串口，按优先级引导操作员完成只读采集与受控 `±1 LSB` 写入/读回/重启/恢复闭环，并默认对设备序列号脱敏。
