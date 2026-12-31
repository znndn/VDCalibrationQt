# 给 Gemini 的现场任务书 | VDSuitFull 出厂 MAG 校准

请直接执行本文。你负责准备工具、提示操作员、记录数据、复算、出图和 GitHub 交接。操作员只负责确认现场状态并手动转动装有设备的盒子。其他开发和后续验收留给 Codex。

**这次只做一项。** 取得一份 VDSuitFull 出厂磁场校准记录，让原版 MATLAB 和 Qt 在同一份记录上分别选样、拟合，并给操作员看两边的校准前后曲线和三轴轨迹。优先拿到节点 1 和 4 在**同一次**采集中都能成功拟合的记录，拿到并核对后即结束。两款软件按同一输入比较，无需操作员再去 MATLAB 重做动作。

- 使用 `vdrecord --mag-only`，固定节点 1、4，约 35 秒。只允许连接、读备份、采集、停流和断开。禁止写入、清空、重置或恢复设备参数，保持出厂 MAG 禁写。不开电机，不读固件版本，不做动态磁检、修复 MAG、其他传感器项目或两机交叉试验。不要运行旧任务书、全套向导、`--mag-pair` 或无任务参数的录制器。
- 保持 MATLAB 1229.2 的算法、采样时间和阈值。不要改源码、原版文件、协议配置或旧记录。若发现问题，保留复现证据交给 Codex。现场完成度按实际结果写，失败的记录也有交接价值。
- 旧记录中，连续转动那次的节点 4 可解，节点 1 在第 3 轮失败。此前展示的盒装动态磁检使用 10 列校准后数据。本次必须取得每节点 15 列的 `qua.vdr`。

## 1. 先把工具准备好，暂不打开串口

在公司电脑使用 PowerShell 7。原工作树通常在 `D:\WorkSpace\VDCalibrationQt`。仓库为 [znndn/VDCalibrationQt](https://github.com/znndn/VDCalibrationQt)，目标分支 `feature/vd-calibration`。以下命令分阶段执行。若终端不保留变量，在本地会话笔记里记好实际路径。

1. 核实 `git remote get-url origin`、`git status -sb` 和 `git log -1 --oneline`。执行 `git fetch origin feature/vd-calibration`。干净且无本地独有提交的目标分支可以 `git merge --ff-only origin/feature/vd-calibration`。若当前目录有他人改动、分支不同或有本地独有提交，从远端尖端新建独立工作树，例如 `git worktree add --detach ..\VDCalibrationQt-mag-时间戳 origin/feature/vd-calibration`，切到新目录。保留原状，不覆盖、暂存或提交他人的工作。没有本地仓库时可克隆上述分支。
2. 确认 `git merge-base --is-ancestor 900756f HEAD` 退出码为 0，并有 `scripts/matlab/vd_mag_report.m`。旧录制器可能在单段结束后又进入修复 MAG，**务必从当前源码重新构建**。记录 `git rev-parse HEAD`，核对其等于 `git rev-parse origin/feature/vd-calibration`。GitHub 暂时不可达时，可用已验证包含修复和脚本的本地干净副本，保留待推送状态。
3. 查找本机授权的原版工程目录，里面应直接包含 `VDCalibrationTools.m`、`VDWAP.m`、`FunctionBase` 或配套安装包。常见位置在下载目录或仓库同级目录下的 `出厂校准Full+mHand20261229.2\出厂校准Full+mHand20260717`。本次参考 `VDCalibrationTools.m` 的 SHA-256 前 12 位为 `912FC5C09E51`，12 月 31 日更新的 `VDWAP.m` 为 `C49F828EFAFC`。有独立更新文件可给 `compare.ps1` 传 `-VdwapFile`，不要替换原件。版本不同请单列版本差异。找不到原版时先保留合格录制和 Qt 诊断，把 MATLAB 对照标为待做。

~~~powershell
$ErrorActionPreference = 'Stop'
$repo = (git rev-parse --show-toplevel).Trim()
Set-Location -LiteralPath $repo
$baseCommit = (git rev-parse HEAD).Trim()
$tag = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
$session = Join-Path $repo "local\field-sessions\$tag-mag"
New-Item -ItemType Directory -Path $session | Out-Null
$qt = if ($env:VD_QT_ROOT) { $env:VD_QT_ROOT } else { 'C:\Qt\6.9.3\msvc2022_64' }
$env:PATH = "$qt\bin;$env:PATH"
$bin = Join-Path $repo 'build\release\bin'
$tool = Join-Path $bin 'vdtool.exe'
& .\scripts\build.ps1 -Config Release -Reconfigure
if ($LASTEXITCODE) { throw '构建失败' }
ctest --test-dir build/release -R '^mag_stride$' --no-tests=error --output-on-failure
if ($LASTEXITCODE) { throw 'MAG 离线测试失败' }
Get-FileHash "$bin\vdrecord.exe",$tool -Algorithm SHA256
~~~

请先检查工具链。若工具链位置有变化，按 [README](../README.md) 设置当前进程的 `VD_QT_ROOT`、`VD_VCVARS` 和 CMake、Ninja 路径。确认授权账号已有可用的本机出厂权限和协议配置。若缺失，按 README 的首次部署步骤由现场授权人员处理。不要复制其他电脑的配置。将实际原版目录赋给 `$src`，用 `Get-Command matlab.exe` 确认 MATLAB 可用。

## 2. 现场只采一段，看到窗口提示再动

先向本人问清楚，等本次回复。不要沿用上次的串口确认。

> 现在只做一次约 35 秒的出厂磁校准，节点 1 和 4。请确认 Full 已开机配对、电量正常，告诉我串口号，断开 MATLAB 和其他占用串口的程序。把盒子移到远离电机、大块金属和磁吸物品的位置，确认线缆允许自由翻转。准备好后告诉我，先不要动。

确认后把实际端口赋给 `$port`。默认仅以 COM3 作为历史线索。核实是 XR21V1410，设备不符或已有录制任务就暂缓。**启动前**告诉操作员下面的动作。进度窗口会自动倒计时，不能依赖聊天消息每秒更新。

> 我现在启动。前 5 秒保持静止。看到“正在采集数据”就开始转。用双手平稳地翻转盒子，让六个面先后朝上，同时绕不同的轴转动，尽量经过各个方向。每面大约用 5 秒转过，经过后继续换向，不用停住等我。看到“数据收集完成”就停止。若窗口没出现或设备不方便转动，先停下告诉我。

只有操作员确认就绪后，才运行本节命令。每次尝试只执行一次录制。`$run` 依次用 `M01`、`M02`、`M03`，不可覆盖。请在支持显示桌面的会话执行。脚本会弹出可见进度窗口，后台进程便于同时检查日志。

~~~powershell
$run = 'M01'
$ports = @(Get-CimInstance Win32_SerialPort | Where-Object {
    $_.DeviceID -eq $port -and $_.PNPDeviceID -like 'USB\VID_04E2&PID_1410*'
})
if ($ports.Count -ne 1 -or (Get-Process vdrecord,vdwritetest -ErrorAction SilentlyContinue)) {
    throw '先核对端口和正在执行的设备任务'
}
$log = "$session\$run-capture.log"
if (Test-Path -LiteralPath $log) { throw '请使用新的尝试编号' }
$job = Start-Process -FilePath (Get-Command pwsh.exe).Source -WorkingDirectory $repo `
    -WindowStyle Hidden -PassThru -RedirectStandardOutput $log `
    -RedirectStandardError "$session\$run-error.log" `
    -ArgumentList @('-NoProfile','-File','scripts\capture-full.ps1',
                    '-ConfirmedFullPort',$port,'-Task','MagOnly')
~~~

从日志 `Recording to ...` 取得本次新目录，赋给 `$cap`。它通常位于 `local\mag-年月日-时分秒-毫秒`。只监看这一路径的 `progress.tsv` 和本次进程。确认行数在增长后才报正在收帧。窗口不可见、握手超时、设备断联或本人要求停止时，立即提示停止动作。若目录已建立且录制仍运行，在该目录创建空文件 `stop` 请求取消。关闭窗口本身不会取消 MAG 采集。等进程退出，核实端口释放，保留已有文件。重试前说明原因并等本人确认。

## 3. 检查记录，断开后再复算

看 `$job.ExitCode`、`complete`、`ended` 和日志。记录应有 `original.vdbackup`、`wire.tsv`、`progress.tsv`、`qua.vdr`，没有 `after.vdr`。备份仅针对本次所选节点。核对首行 `task=mag`、`mode=qua`、`width=15`、`hz=60`、`nodes=[1,4]` 和尾行 `capture`。正式样本应有完整尾行、无采集错误和帧序缺口、无缺失节点，经过完整 35 秒。采集行数以实际为准。下面分两段执行。先看文件和进程状态，缺文件时保留异常信息。原版不可用时直接跳到本节最后一条的 Qt 诊断。

~~~powershell
$job.WaitForExit()
$job.Refresh()
$capLine = Select-String -LiteralPath $log -Pattern '^Recording to (.+)$' | Select-Object -Last 1
if (!$capLine) { throw '未找到本轮录制路径，检查错误日志' }
$cap = $capLine.Matches[0].Groups[1].Value.Trim()
$vdr = Join-Path $cap 'qua.vdr'
Get-Content -LiteralPath $vdr -Encoding UTF8 -TotalCount 1 | ConvertFrom-Json
Get-Content -LiteralPath $vdr -Encoding UTF8 -Tail 1 | ConvertFrom-Json
Get-FileHash -LiteralPath $vdr,"$cap\original.vdbackup" -Algorithm SHA256
~~~

~~~powershell
$cmpLog = "$session\$run-compare.log"
$argsRef = @{Source=$src; Tool=$tool; Recording=$vdr; MagStride=$true}
# 如本机另有 12 月 31 日授权更新文件，在这里设置 $argsRef.VdwapFile 为实际路径
& .\scripts\compare.ps1 @argsRef *> $cmpLog
$hit = Select-String -LiteralPath $cmpLog -Pattern '^Verified in (.+)$' | Select-Object -Last 1
if (!$hit) { throw '复算未完成，请核对本轮日志和比较目录' }
$cmp = $hit.Matches[0].Groups[1].Value.Trim()
Get-Content "$cmp\comparison.txt","$cmp\cpp\mag-stride.txt" -Encoding UTF8
~~~

- `compare.ps1 -MagStride` 用同一份实机数据执行 Qt 和隔离的 MATLAB 原版计算。主结论使用 `mag`（legacy），原版按 10 列步长判断运动，按 15 列记录中的真实磁场三轴求解。`magLayout` 只帮助定位选样差异。不能用另一条路径的成功替代原版失败。
- 分别核对 `cpp` 和 `matlab` 下的 `mag.mask.csv`、`mag_1.invalidIteration.csv`、`mag_4.invalidIteration.csv`。记录入选数、掩码差异行数和首处分歧。`0` 表示拟合有效，正数为首次无效轮次，负数表示其他错误。有效节点再查 `.corrected.csv`、`.params.csv` 和 `comparison.txt`。前九项量化差看 `max_lsb`，第十项是拟合半径。
- `Verified in` 或全 `PASS` 也可能表示两边在同一轮失败。`vdtool mag-stride` 返回 2 时检查具体路径和失败原因。若 MATLAB 暂时不能运行，单独用 `& $tool mag-stride $vdr "$session\$run-qt"` 留下诊断。若只是构建、脚本、选样或软件差异，就用已有记录排查，勿让操作员重复动作。

## 4. 出图，决定是否还需采集

在同一终端用刚得到的 `$cmp`。脚本只读取本次双方导出值，分别绘制原版的模长曲线和三轴轨迹，统一两端坐标范围。每个成功节点一张本地 PNG，失败节点在表中保留轮次。

~~~powershell
$env:VD_MAG_COMPARE = $cmp
$mp = (Get-Command matlab.exe -ErrorAction Stop).Source
$sc = (Resolve-Path '.\scripts\matlab').Path
$pr = Start-Process -FilePath $mp -WorkingDirectory $sc -WindowStyle Hidden -Wait -PassThru `
    -ArgumentList @('-wait','-sd',('"' + $sc + '"'),'-logfile',('"' + $cmp + '\plots.log"'),
                    '-batch','"vd_mag_report(getenv(''VD_MAG_COMPARE''))"')
if ($pr.ExitCode) { throw "出图失败，查看 $cmp\plots.log" }
Get-Content -LiteralPath "$cmp\mag-report\summary.md" -Encoding UTF8
~~~

请在现场展示 `mag-report\mag-1.png`、`mag-4.png` 中实际生成的图片。先讲清两款软件在相同样本上校正模长、三轴及参数相差多少，再说明校准后模长相对各自拟合半径的均方根误差（G）。后者描述本次拟合的离散程度，不能用来推算绝对姿态精度。沿用项目现有比较规则，保留数字和人的观察，勿自设工程验收线。

- **成功**　同一段完整实测中，原版路径两节点的两端拟合均有效，掩码完全一致，校正值和参数比较通过，九项量化差均为零。此时停止采集。`magLayout` 若失败则单列。结论限定为本次节点 1、4 的同数据复算。
- **部分成功或失败**　告知哪个节点在哪轮失败。若动作只围绕单轴或某方向明显缺少覆盖，下一次从不同朝向开始，平稳转过更多方向。如果记录中断，先处理连接问题。每次征得操作员同意再补一段，默认最多三次，成功即停。不拼接、不裁头、不改时长、不跨次凑成两节点成功。若已发现两端计算不一致，保留首个差异和完整输入，交给 Codex。无法继续时照常交接。

## 5. 通过 GitHub 交付

**本机留全，公开仓库交脱敏报告。** 每次尝试保留独立文件。实际尝试采集后再交现场报告。若仅做了环境准备，告知阻塞项，不要提交空白报告。

1. 在 `$session\HANDOFF.md` 写清每次尝试编号、操作方法和异常、原版与 Qt 版本、源提交号、命令、退出码、原始录制与备份 SHA-256、所有产物相对仓库根目录的路径。列清新增、修改的文件与原因，便于 Codex 按 `M01` 等编号找到对应的 `$cap`、`$cmp`、日志、选样、图片和参考输出。保留本地原件，写清实际是否改写设备、是否已释放串口。
2. 在 `docs/evidence/full-mag-<本次时间戳>.md` 新建一份中文报告。逐段标注“完整、部分可用、失败或待复算”，附上经核对的 `summary.md` 表格、总行数、选样差、原版与布局路径各自的结论、肉眼观察、复现步骤、剩余问题。可用相对路径指向本机 `local/field-sessions/<时间戳>-mag/HANDOFF.md`，注明须在采集电脑上打开。对比时注明复算的是同一份数据，另列每个节点曲线是否有持续偏移、突变或异常方向。完整轨迹图仅在现场展示。
3. GitHub 仓库公开。只提交这份脱敏 Markdown。不要上传 `local/`、`build/`、录制、设备标识、完整参数、逐样本曲线、备份、原始日志、MAT 文件、协议、原版源码、含个人信息的路径或压缩包。禁止 `git add .`、强制推送和覆盖已有记录。

先查看 `git status -sb` 和 `git diff --cached --name-only`。确认暂存区为空，当前提交仍是本轮工具版本。按下面步骤逐条执行，任一步失败先处理原因。

~~~powershell
$report = "docs/evidence/full-mag-$tag.md"
git add -- $report
git diff --cached --name-only
git diff --cached --check
git diff --cached
# 人工核对差异中只有本轮脱敏报告，再继续
git commit -m "Record VDSuitFull factory MAG comparison $tag" -- $report
git fetch origin feature/vd-calibration
git log --oneline origin/feature/vd-calibration..HEAD
# 应只有上述一条提交。核对远端没有分叉后推送
git push origin HEAD:refs/heads/feature/vd-calibration
git rev-parse HEAD
git ls-remote --heads origin feature/vd-calibration
~~~

确认两个提交号相同。若远端已前进，在基于新远端的独立干净工作树只拣选这份报告的提交，重新核对后推送。若权限、网络或分支保护阻止推送，保留本地提交和报告，明确写出原因和待推送命令。不要将未验证的本地提交称为已交付。

**最后回复操作员**　简明列出节点 1、4 各自的结果、软件差值和拟合误差，给出本机校准图、`HANDOFF.md` 路径、推送状态、提交号和 GitHub 报告链接 `https://github.com/znndn/VDCalibrationQt/blob/<提交号>/docs/evidence/full-mag-<本次时间戳>.md`。告知串口状态、是否下发和仍缺的证据。若需要 Codex 后续排查，指出最有用的一次记录。到此结束。
