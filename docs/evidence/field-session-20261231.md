# VDSuitFull 只读实机采样会话记录（2026-12-31，公开脱敏版）

> [!CAUTION]
> 本文件及同目录 `field-session-20261231.csv` / `field-session-20261231-events.tsv` 仅包含**公开脱敏后的采集元数据、结构校验统计、现场操作员确认与文件 SHA-256**，不包含任何密码、凭据、DPAPI 配置、真实设备序列号、`*.vdbackup` 参数内容、`*.vdr` / `*.mat` / `wire.tsv` 原始采集文件或本机绝对路径。原始数据仅保留在本地被 `.gitignore` 忽略的 `local/field-sessions/20261231-090255-912/`。

## 1. 会话结论

- **时间与时区**：`2026-12-31T09:02:55+08:00` 至 `2026-12-31T09:51:09+08:00`
- **目标设备（匿名）**：`VDSuitFull`、`COM3`（`XR21V1410`，`VID 04E2 / PID 1410`）、协议 `v3`、`60 Hz`、同设备匿名指纹 `device_sha12=30c5f05bfd2d`、供电读数 `3.831–4.05 V`（历史复用 `3.831–3.838 V`，本轮新采 `3.884–4.05 V`）
- **工具版本**：采集阶段两仓 HEAD 均为 `3b3daad864a77b0db59ed7949b7cce7e96eabc4e`；`vdrecord.exe` SHA-256 `96C9D75D85A40057D3731FD7CC9B9DCC73CD33A14C267EB13F0F106311CC94A7`（`365568` 字节）
- **完成度**：**8 / 8 推荐输入全部齐备**（历史复用 `2` 项 + 本轮新采 `6` 项；另保留 `1` 份额外完整 `acc` 备选与 `5` 份边界/中断/失败记录）
- **设备安全性**：**未发生任何参数写入、Reset、恢复或 `0xf1` 版本读取（`0` 次）**；采集收尾时无 `vdrecord.exe` / `vdwritetest.exe` 进程运行，`COM3` 已释放。
- **验证边界**：以下 `8` 项当前均为**原始结构核验通过的「候选」**，尚未在本轮执行 MATLAB R2020a 同输入双算、`0 LSB` 量化证明、三档 `gyroCombined` 或受控 `±1 LSB` 写入/读回/重启/恢复闭环。

## 2. 推荐输入清单（供离线双算与复核）

| 用途 | 尝试编号 | 来源 | 相对目录（本地 `local/`） | 关键实测统计（`0` 缺节点 / `errors=0` / `gaps=0`） |
| --- | --- | --- | --- | --- |
| 静态 GYR + 时间 | `R006-static-090844` | 本轮新采 | `field-sessions/20261231-090255-912/captures/static-qt-20261231-090844-485` | `1320` 行 / `2423` 批 / `22.62 s` / 第 1 行起 27 节点全齐 / `selected=1000` / `time=true` |
| 动态 GYR `8000` | `R002-hist-gyr8000` | 历史复用 | `gyr8k-clean-20261230-182356-911` | `6178` 行 / `11329` 批 / `103.59 s` / 24 面 / `1199` 入选 / 无 `low-speed`（第 2215 行节点 5 低速未入选） |
| 动态 GYR `24000` | `R001-hist-gyr24000` | 历史复用 | `gyr24k-clean-20261230-182037-791` | `6222` 行 / `11492` 批 / `104.30 s` / 24 面 / `1199` 入选 / 无 `low-speed` |
| 动态 GYR `36000` | `R007-gyr36000-091651` | 本轮新采 | `field-sessions/20261231-090255-912/captures/gyr36k-clean-20261231-091651-323` | `5794` 行 / `10687` 批 / `97.17 s` / 24 面 / `1199` 入选 / 无 `low-speed` / `dup_skip=323` |
| 电机 `01` 测速 `8000` | `R011-motor8000-092610` | 本轮新采 | `field-sessions/20261231-090255-912/captures/motor8k-qt-20261231-092610-729` | `22292` 行 / `372.11 s` / `speed-eligible=10 turns` / `0.174033115694 rad/s` / 积分 `3595.79°` / 比例 `1.00117` / 误差 `1.41658°` / 时间比例 `0.999843` |
| 电机 `01` 测速 `24000` | `R012-motor24000-093659` | 本轮新采 | `field-sessions/20261231-090255-912/captures/motor24k-qt-20261231-093659-176` | `7753` 行 / `129.79 s` / `speed-eligible=10 turns` / `0.523107414633 rad/s` / 积分 `3573.02°` / 比例 `1.00755` / 误差 `4.25466°` / 时间比例 `0.999755` |
| 电机 `01` 测速 `36000` | `R010-motor36000-092202` | 本轮新采 | `field-sessions/20261231-090255-912/captures/motor36k-qt-20261231-092202-214` | `5835` 行 / `97.81 s` / `speed-eligible=10 turns` / `0.763647723833 rad/s` / 积分 `3605.88°` / 比例 `0.998369` / 误差 `1.30847°` / 时间比例 `0.999739` |
| 动态磁场检测（节点 `1, 4`） | `R015-dyndet-094714` | 本轮新采 | `field-sessions/20261231-090255-912/captures/dyndet-qt-20261231-094714-367` | `867` 行 / `15.01 s` / `564` 入选；ID 1 `0.00195525 G`（正常，修正后 `0.00451924 G`）；ID 4 `0.00377008 G`（正常，修正后 `0.00647976 G`） |

完整 15 行记录（含历史 `R004-hist-acc`、额外完整备选 `R009-acc-091146` 与全部诊断/中断/失败尝试）及 SHA-256 见 [`field-session-20261231.csv`](field-session-20261231.csv)，时间线见 [`field-session-20261231-events.tsv`](field-session-20261231-events.tsv)。

## 3. 备份基线与操作员补充确认

- **同基线一致性**：全部 27 节点备份 SHA-256 均为 `46A930E5B57DFD3424646DAB0A78EA81B4A3B5D044DBC072398E39A70D6778B9`；3 份单节点测速备份 SHA-256 均为 `01A4459DBBAB948A59540DAEF39F9AE6F3D5D76E0776D130DAA67B3184275C24`（已核对节点 `1` 与基线一致）；`R015` 双节点备份 SHA-256 `6B497652355435775647239D389DBB10F9BAF6622CAB40B537CD9B1BA0A64FF0`（已核对节点 `1, 4` 与基线一致）。
- **操作员确认（`2026-12-31T09:51:09+08:00` 闭环）**：
  - 三档电机 `10` 圈（`8000` / `24000` / `36000`）：均为**顺时针、无异常**，计圈依据为**目测参照物，误差不超过 `1/5` 圈（`±0.2` 圈 / `±72°` 内）**。
  - `R015` 动态磁场检测：具体距离无法精确判断，操作员确认**已尽量远离电子设备**；因未再另行细述握持方式，**暂不标为穿戴验证**。
  - 现场体验反馈：原版固定 `15 s`（有效转动 `10 s`）偏短，`20 s` 更易覆盖六面（本轮未修改代码或门限）。

## 4. 保留的边界 / 中断 / 失败记录

- `R003-hist-static-boundary`（昨日 `static-qt-20261230-180112-052`）与 `R005-static-090621`：均出现前 `5` 行缺手套节点（`mask=0x1fedf`），重试 `R006` 即从第 1 行起 27 节点全齐。`R005` 期间误点两次「MATLAB 双算对照」被 `vdtool replay` 退出码 `2` 拦截（留存副产物未删，未主动运行 MATLAB）。
- `R008-acc-091107-cancelled`：提前取消（仅 `4` 面），`R009-acc-091146` 为额外完整 24 面 `acc` 备选（优先仍复用已有 109/109 对照的 `R004-hist-acc`）。
- `R013-gyr8000-092549-cancelled`：误点 `gyr8000` 于 `128` 行取消后改测 `motor8000`。
- `R014-dyndet-094624-fail`：首次发起 `detectDynamic` 时 `0x80` 握手无应答，50 s 后重试 `R015` 成功。
- `R010`（`motor36k`）：操作员最初口头误以为 `24000`，目录元数据及实测角速度 `0.763648 rad/s` 均确认是 `36000` 档。

## 5. 供授权本机环境复核的命令（不接串口）

取得本地 `local/` 原始数据并核对 `field-session-20261231.csv` 的 SHA-256 后，可执行：

~~~powershell
.\scripts\compare.ps1 -Recording local/field-sessions/20261231-090255-912/captures/static-qt-20261231-090844-485/qua.vdr
.\scripts\compare.ps1 -Recording local/gyr8k-clean-20261230-182356-911/qua.vdr
.\scripts\compare.ps1 -Recording local/gyr24k-clean-20261230-182037-791/qua.vdr
.\scripts\compare.ps1 -Recording local/field-sessions/20261231-090255-912/captures/gyr36k-clean-20261231-091651-323/qua.vdr
.\scripts\compare.ps1 -Recording local/field-sessions/20261231-090255-912/captures/motor8k-qt-20261231-092610-729/qua.vdr
.\scripts\compare.ps1 -Recording local/field-sessions/20261231-090255-912/captures/motor24k-qt-20261231-093659-176/qua.vdr
.\scripts\compare.ps1 -Recording local/field-sessions/20261231-090255-912/captures/motor36k-qt-20261231-092202-214/qua.vdr
.\scripts\compare.ps1 -Recording local/field-sessions/20261231-090255-912/captures/dyndet-qt-20261231-094714-367/after.vdr -Task detectDynamic
~~~
