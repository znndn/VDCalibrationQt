# VDCalibrationQt 实机验证向导小程序（WinForms GUI）
# 仅用于引导操作员配合进行已确认的 Full 实机验证；不会隐式写入设备或自动触发电机。
param(
    [string]$LocalRoot = 'D:\WorkSpace\VDCalibrationQt\local',
    [string]$Source = "$env:USERPROFILE\Downloads\出厂校准Full+mHand20260717",
    [string]$BinDir = '',
    [string]$VdwapFile = ''
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
[System.Windows.Forms.Application]::EnableVisualStyles()

$repoRoot = Split-Path -Parent $PSScriptRoot
if (!$BinDir) {
    $candidates = @(
        (Join-Path $repoRoot 'build\release\bin'),
        'D:\WorkSpace\VDCalibrationQt\build\release\bin'
    )
    foreach ($c in $candidates) {
        if ((Test-Path -LiteralPath (Join-Path $c 'vdrecord.exe')) -and
            (Test-Path -LiteralPath (Join-Path $c 'vdwritetest.exe'))) {
            $BinDir = $c
            break
        }
    }
}
if (!$BinDir -or !(Test-Path -LiteralPath (Join-Path $BinDir 'vdrecord.exe'))) {
    [void][System.Windows.Forms.MessageBox]::Show(
        "未找到 vdrecord.exe / vdwritetest.exe，请先完成 Release 构建。",
        "VDCalibrationQt 实机向导",
        [System.Windows.Forms.MessageBoxButtons]::OK,
        [System.Windows.Forms.MessageBoxIcon]::Error)
    exit 1
}

$qtBin = if ($env:VD_QT_ROOT) { Join-Path $env:VD_QT_ROOT 'bin' } else { 'C:\Qt\6.9.3\msvc2022_64\bin' }
if (Test-Path -LiteralPath $qtBin) {
    $env:PATH = "$qtBin;$BinDir;$env:PATH"
} else {
    $env:PATH = "$BinDir;$env:PATH"
}
if (!(Test-Path -LiteralPath $LocalRoot)) {
    New-Item -ItemType Directory -Path $LocalRoot -Force | Out-Null
}

$statusFile = Join-Path $LocalRoot 'field-session-status.json'
$state = @{
    tasks = @{}
    activeDir = ''
    activeTask = ''
    activeProcess = $null
    lastPreviewFile = ''
    lastApplyToken = ''
    lastRestoreToken = ''
    lastWriteNode = 1
    lastWriteMode = 'acc-1lsb'
    lastBackupPath = ''
    needsRebootAfterVersions = $false
}

function Load-SessionState {
    if (Test-Path -LiteralPath $statusFile) {
        try {
            $raw = Get-Content -LiteralPath $statusFile -Raw -Encoding UTF8 | ConvertFrom-Json
            if ($raw.tasks) {
                foreach ($p in $raw.tasks.PSObject.Properties) {
                    $state.tasks[$p.Name] = @{
                        status = [string]$p.Value.status
                        dir    = [string]$p.Value.dir
                        note   = [string]$p.Value.note
                    }
                }
            }
        } catch {}
    }
}
function Save-SessionState {
    $obj = [ordered]@{
        updated_at = (Get-Date -Format 'yyyy-MM-ddTHH:mm:ssK')
        tasks = $state.tasks
    }
    $obj | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $statusFile -Encoding UTF8
}
Load-SessionState

function Get-GyrInstructions([int]$Speed) {
    return "1. 按现场规程确认夹具、线缆与急停条件。记录 $Speed 档，先匀速再采集，保持初始转轴和转速稳定。`r`n2. 前 200 行完成后，按提示逐次改变转轴方向，每个方向保持稳定。程序不控制电机。`r`n3. 满 24 面自动结束。按规程停机。如需中断，安全优先，本段留作诊断。"
}
# 按优先级排列的实机测试清单（最省现场时间）
$taskList = @(
    [pscustomobject]@{
        Id='static'; Priority='P1'; Name='静止 GYR + 时间比例 (Qt 原生)'; Est='~25 秒'; Flag='--static'; Prefix='static-qt'; Goal=1000;
        Instructions="1. 将整套 Full 传感器平放在稳定桌面，完全不要触碰。`r`n2. 点击「开始本项 (只读)」，等待收满 1000 行自动结束。`r`n3. 作用：补齐 Qt 原生静止 GYR 采集来源，并与 12-29 MATLAB 录制对照物理指标。"
        DoneHint='自动收满 1000 行后可点击「运行 MATLAB 双算对照」。'
    },
    [pscustomobject]@{
        Id='acc'; Priority='P1'; Name='出厂 ACC 24 面 (Qt 原生)'; Est='~2 分钟'; Flag='--acc'; Prefix='acc-qt'; Goal=24;
        Instructions="1. 先保持静止，等待顶部横幅变为「初始化完成」。`r`n2. 每当横幅提示【已完成 X / 24 面，请换面】，把整套设备换一个明显不同的重力朝向并保持静止。`r`n3. 避免只绕竖直轴旋转。满 24 面自动完成。"
        DoneHint='作用：补齐 Qt 原生 ACC 24 面采集来源，对比 12-29 MATLAB 拟合 RMSE/半径。'
    },
    [pscustomobject]@{
        Id='gyr24000'; Priority='P2'; Name='干净动态 GYR 24000 档 (无停机行)'; Est='~2 分钟'; Flag='--gyr-24000'; Prefix='gyr24k-clean'; Goal=24;
        Instructions=(Get-GyrInstructions 24000)
        DoneHint='上次 152428 混入了 256 行低速数据被门禁拦截；本次验证干净动态 GYR 校准。'
    },
    [pscustomobject]@{
        Id='gyr8000'; Priority='P2'; Name='干净动态 GYR 8000 档 (联合校准)'; Est='~2 分钟'; Flag='--gyr-8000'; Prefix='gyr8k-clean'; Goal=24;
        Instructions=(Get-GyrInstructions 8000)
        DoneHint='用于后续与 24000/36000/static 组装真实 gyroCombined 联合校准。'
    },
    [pscustomobject]@{
        Id='gyr36000'; Priority='P2'; Name='干净动态 GYR 36000 档 (联合校准)'; Est='~2 分钟'; Flag='--gyr-36000'; Prefix='gyr36k-clean'; Goal=24;
        Instructions=(Get-GyrInstructions 36000)
        DoneHint='用于后续与 8000/24000/static 组装真实 gyroCombined 联合校准。'
    },
    [pscustomobject]@{
        Id='motor24000'; Priority='P2'; Name='电机 24000 档 · 10 圈 (Qt 原生)'; Est='~2.5 分钟'; Flag='--motor 24000 --node 1 --circles 10 --motor-id 1'; Prefix='motor24k-qt'; Goal=0;
        Instructions="1. 将节点 1 固定在电机夹具上（确认 10 圈行程安全）。`r`n2. 点击开始 → 静置约 2 秒 → 由操作员启动电机旋转【正好 10 圈】后停稳。`r`n3. 停稳约 2 秒后点击「结束并保存」。`r`n4. 若圈数不是 10 圈，本工具会按门禁拒收实测速度。"
        DoneHint='对比 12-29 MATLAB 录制（速度 0.519021 rad/s，误差 8.94°）。'
    },
    [pscustomobject]@{
        Id='motor8000'; Priority='P3'; Name='电机 8000 档 · 10 圈 (三档齐备)'; Est='~5 分钟'; Flag='--motor 8000 --node 1 --circles 10 --motor-id 1'; Prefix='motor8k-qt'; Goal=0;
        Instructions="1. 节点 1 固定在电机夹具上。`r`n2. 点击开始 → 静置约 2 秒 → 8000 档正好转满 10 圈并停稳。`r`n3. 停稳后点击「结束并保存」。"
        DoneHint='若现场时间紧张可先跳过（系统将整组回退默认速度）。'
    },
    [pscustomobject]@{
        Id='motor36000'; Priority='P3'; Name='电机 36000 档 · 10 圈 (三档齐备)'; Est='~2 分钟'; Flag='--motor 36000 --node 1 --circles 10 --motor-id 1'; Prefix='motor36k-qt'; Goal=0;
        Instructions="1. 节点 1 固定在电机夹具上。`r`n2. 点击开始 → 静置约 2 秒 → 36000 档正好转满 10 圈并停稳。`r`n3. 停稳后点击「结束并保存」。"
        DoneHint='三档齐备即可验证实测速度替代默认速度的联合 GYR 校准。'
    },
    [pscustomobject]@{
        Id='detectDynamic'; Priority='P4'; Name='穿戴/远离金属动态 MAG 检测 (15s)'; Est='~20 秒'; Flag='--detect-dynamic --nodes 1,4'; Prefix='dyndet-qt'; Goal=0;
        Instructions="1. 远离桌面磁铁/钢架，手持或穿戴节点 1、4。`r`n2. 前 5 秒倒计时保持静止，显示「还剩 Xs」后多方向平稳转动。`r`n3. 满 15 秒自动结束。"
        DoneHint='替代之前借用盒子转动记录的动态检测（上次 ID 1/4 超 0.02 G）。'
    },
    [pscustomobject]@{
        Id='versions'; Priority='P5'; Name='固件/硬件版本读取 (0xf1, 完后需重启)'; Est='~10 秒'; Flag='--versions'; Prefix='ver'; Goal=0;
        Instructions="1. 建议所有采集完成后最后再测，避免反复重启控制器。`r`n2. 保持 Full 控制器上电、设备静置即可。`r`n3. 原版固件执行 0x25/0xf7 后会停留在明文模式，读取结束后必须同时拔插 USB 线/接收器并断电重启控制器 5–10 秒（仅重启控制器不能退出接收器 0x25 明文模式）。"
        DoneHint='重要：0xf1 版本读取已通过 17/17（身体 FW 4.2 / 手套根 5、8 FW 3.3），无需重复点击。'
    }
)

function Find-DefaultBackup {
    $candidates = Get-ChildItem -LiteralPath $LocalRoot -Filter 'original.vdbackup' -Recurse -ErrorAction SilentlyContinue |
        Sort-Object LastWriteTime -Descending
    if ($candidates) { return $candidates[0].FullName }
    return ''
}
function Get-FileSha256Short([string]$path) {
    if (!$path -or !(Test-Path -LiteralPath $path)) { return '' }
    return (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash
}
function Get-FieldCaptureIssue([string]$TaskId, [string]$Path) {
    if (Test-Path -LiteralPath (Join-Path $Path 'stop')) { return '已取消' }
    if (Test-Path -LiteralPath (Join-Path $Path 'incomplete-selection')) { return '选样未完成或节点缺帧' }
    if (Test-Path -LiteralPath (Join-Path $Path 'low-speed')) { return '含低速(诊断)' }
    if (($TaskId -like 'gyr*' -or $TaskId -eq 'acc') -and
        !(Test-Path -LiteralPath (Join-Path $Path 'all-faces'))) { return '未满24面' }
    if ($TaskId -like 'motor*' -and
        !(Test-Path -LiteralPath (Join-Path $Path 'speed-eligible'))) { return '测速未通过' }
    if ($TaskId -eq 'detectDynamic' -and
        !(Test-Path -LiteralPath (Join-Path $Path 'detect-dynamic-summary.txt'))) { return '磁检未完成' }
    if (Test-Path -LiteralPath (Join-Path $Path 'clock-issues.txt')) { return '时间倒退，需核对' }
    return ''
}
function Detect-Ports([Windows.Forms.ComboBox]$combo) {
    $prev = $combo.Text
    $combo.Items.Clear()
    $ports = Get-CimInstance Win32_SerialPort -ErrorAction SilentlyContinue | Where-Object {
        $_.PNPDeviceID -like 'USB\VID_04E2&PID_1410*'
    }
    foreach ($p in $ports) {
        [void]$combo.Items.Add($p.DeviceID)
    }
    if ($combo.Items.Count -gt 0) {
        if ($prev -and $combo.Items.Contains($prev)) { $combo.Text = $prev }
        else { $combo.SelectedIndex = 0 }
    }
}

# 主窗口
$form = New-Object Windows.Forms.Form
$form.Text = 'VDCalibrationQt · 实机验证向导 (Full v3)'
$form.ClientSize = New-Object Drawing.Size(1020, 680)
$form.StartPosition = 'CenterScreen'
$form.Font = New-Object Drawing.Font('Microsoft YaHei UI', 9.5)
$form.MinimumSize = New-Object Drawing.Size(960, 640)

# 顶部工具栏
$topPanel = New-Object Windows.Forms.Panel
$topPanel.Dock = 'Top'
$topPanel.Height = 52
$topPanel.BackColor = [Drawing.Color]::FromArgb(242, 245, 250)

$lblPort = New-Object Windows.Forms.Label
$lblPort.Text = '已确认 Full 串口:'
$lblPort.SetBounds(14, 15, 130, 24)
$cmbPort = New-Object Windows.Forms.ComboBox
$cmbPort.SetBounds(145, 12, 95, 28)
$cmbPort.DropDownStyle = 'DropDownList'
$btnRefreshPort = New-Object Windows.Forms.Button
$btnRefreshPort.Text = '刷新串口'
$btnRefreshPort.SetBounds(248, 11, 86, 29)
$lblSafety = New-Object Windows.Forms.Label
$lblSafety.Text = '安全提示: 序列号自动脱敏；默认只读采集；写入须在独立页签预览并确认'
$lblSafety.ForeColor = [Drawing.Color]::FromArgb(40, 90, 140)
$lblSafety.SetBounds(352, 15, 650, 24)
$topPanel.Controls.AddRange(@($lblPort, $cmbPort, $btnRefreshPort, $lblSafety))
$form.Controls.Add($topPanel)

# 选项卡
$tabs = New-Object Windows.Forms.TabControl
$tabs.Dock = 'Fill'
$form.Controls.Add($tabs)
$tabs.BringToFront()

# ===== Tab 1: 只读实机采集与双算对照 =====
$tabRead = New-Object Windows.Forms.TabPage
$tabRead.Text = '  1. 只读实机验证向导  '
$tabs.TabPages.Add($tabRead)

$listView = New-Object Windows.Forms.ListView
$listView.View = 'Details'
$listView.FullRowSelect = $true
$listView.GridLines = $true
$listView.HideSelection = $false
$listView.SetBounds(12, 12, 415, 420)
[void]$listView.Columns.Add('优先级', 56)
[void]$listView.Columns.Add('验证项', 210)
[void]$listView.Columns.Add('耗时', 65)
[void]$listView.Columns.Add('状态', 75)
$tabRead.Controls.Add($listView)

$lblAlready = New-Object Windows.Forms.Label
$lblAlready.SetBounds(12, 440, 415, 130)
$lblAlready.ForeColor = [Drawing.Color]::FromArgb(65, 80, 95)
$lblAlready.Text = "已验/无需重采（已计入 docs/evidence）:`r`n" +
    "• 基础检测 120行 (55/55, 误差 0)`r`n" +
    "• 静态检测 299行 (55/55, 2.93e-14 AD)`r`n" +
    "• 修复 ACC / GYR / MAG (109/109, 82/82, 9/9, 0 LSB)`r`n" +
    "• 326.9s 时钟回绕 (身体2次/手套7次, 0 回退/0 缺帧)`r`n" +
    "• 15列 MAG 双路径诊断 (保持禁写)`r`n" +
    "• 5圈电机奇异点 (保持拒收)"
$tabRead.Controls.Add($lblAlready)

# 右侧指引区
$banner = New-Object Windows.Forms.Label
$banner.SetBounds(442, 12, 550, 58)
$banner.TextAlign = 'MiddleCenter'
$banner.Font = New-Object Drawing.Font('Microsoft YaHei UI', 14, [Drawing.FontStyle]::Bold)
$banner.BackColor = [Drawing.Color]::FromArgb(230, 238, 248)
$banner.ForeColor = [Drawing.Color]::FromArgb(25, 55, 95)
$banner.Text = '请在左侧选择一项实机测试'
$tabRead.Controls.Add($banner)

$lblInstTitle = New-Object Windows.Forms.Label
$lblInstTitle.Text = '现在请你做什么:'
$lblInstTitle.Font = New-Object Drawing.Font('Microsoft YaHei UI', 10, [Drawing.FontStyle]::Bold)
$lblInstTitle.SetBounds(442, 80, 300, 22)
$tabRead.Controls.Add($lblInstTitle)

$txtInst = New-Object Windows.Forms.TextBox
$txtInst.Multiline = $true
$txtInst.ReadOnly = $true
$txtInst.BackColor = [Drawing.Color]::White
$txtInst.SetBounds(442, 104, 550, 120)
$tabRead.Controls.Add($txtInst)

$progBar = New-Object Windows.Forms.ProgressBar
$progBar.SetBounds(442, 234, 550, 24)
$progBar.Maximum = 24
$tabRead.Controls.Add($progBar)

$lblLive = New-Object Windows.Forms.Label
$lblLive.SetBounds(442, 264, 550, 38)
$lblLive.Text = '空闲'
$tabRead.Controls.Add($lblLive)

$btnStart = New-Object Windows.Forms.Button
$btnStart.Text = '开始本项 (只读)'
$btnStart.BackColor = [Drawing.Color]::FromArgb(30, 120, 75)
$btnStart.ForeColor = [Drawing.Color]::White
$btnStart.FlatStyle = 'Flat'
$btnStart.SetBounds(442, 310, 134, 38)

$btnFinish = New-Object Windows.Forms.Button
$btnFinish.Text = '结束并保存'
$btnFinish.Enabled = $false
$btnFinish.SetBounds(584, 310, 110, 38)

$btnCancel = New-Object Windows.Forms.Button
$btnCancel.Text = '取消 (留档)'
$btnCancel.Enabled = $false
$btnCancel.SetBounds(702, 310, 100, 38)

$btnCompare = New-Object Windows.Forms.Button
$btnCompare.Text = 'MATLAB 双算对照'
$btnCompare.SetBounds(810, 310, 118, 38)

$btnSkip = New-Object Windows.Forms.Button
$btnSkip.Text = '跳过'
$btnSkip.SetBounds(934, 310, 58, 38)
$tabRead.Controls.AddRange(@($btnStart, $btnFinish, $btnCancel, $btnCompare, $btnSkip))

$txtLog = New-Object Windows.Forms.TextBox
$txtLog.Multiline = $true
$txtLog.ReadOnly = $true
$txtLog.ScrollBars = 'Vertical'
$txtLog.Font = New-Object Drawing.Font('Consolas', 9)
$txtLog.SetBounds(442, 358, 550, 212)
$tabRead.Controls.Add($txtLog)

# ===== Tab 2: 受控 ±1 LSB 写入/读回/重启/恢复闭环 =====
$tabWrite = New-Object Windows.Forms.TabPage
$tabWrite.Text = '  2. 受控写入/读回/恢复闭环 (±1 LSB)  '
$tabs.TabPages.Add($tabWrite)

$lblWIntro = New-Object Windows.Forms.Label
$lblWIntro.SetBounds(16, 14, 965, 42)
$lblWIntro.ForeColor = [Drawing.Color]::FromArgb(120, 50, 20)
$lblWIntro.Text = "安全门禁: 本页仅执行 ±1 LSB 可逆探针（ACC 0.0001 m/s² / GYR 0.0001 rad/s / TIME 1e-9），绝不隐式写入。`r`n" +
    "流程: 1) 预览（零写入）→ 2) 勾选确认后执行写入并自动读回 → 3) 请操作员重启控制器 → 4) 断电后只读复验持久性 → 5) 勾选确认后恢复原备份并最终复验。"
$tabWrite.Controls.Add($lblWIntro)

$lblBk = New-Object Windows.Forms.Label
$lblBk.Text = '原始备份 (.vdbackup):'
$lblBk.SetBounds(16, 66, 155, 24)
$txtBk = New-Object Windows.Forms.TextBox
$txtBk.SetBounds(172, 64, 650, 25)
$txtBk.Text = Find-DefaultBackup
$btnBrowseBk = New-Object Windows.Forms.Button
$btnBrowseBk.Text = '选择…'
$btnBrowseBk.SetBounds(830, 62, 70, 28)
$lblNode = New-Object Windows.Forms.Label
$lblNode.Text = '目标根节点 (0–16):'
$lblNode.SetBounds(16, 102, 130, 24)
$numNode = New-Object Windows.Forms.NumericUpDown
$numNode.Minimum = 0; $numNode.Maximum = 16; $numNode.Value = 1
$numNode.SetBounds(148, 99, 60, 26)
$lblWMode = New-Object Windows.Forms.Label
$lblWMode.Text = '探针项:'
$lblWMode.SetBounds(228, 102, 58, 24)
$cmbWMode = New-Object Windows.Forms.ComboBox
$cmbWMode.DropDownStyle = 'DropDownList'
[void]$cmbWMode.Items.AddRange(@('acc-1lsb', 'gyr-1lsb', 'time-1lsb'))
$cmbWMode.SelectedIndex = 0
$cmbWMode.SetBounds(288, 99, 120, 26)
$lblBkHint = New-Object Windows.Forms.Label
$lblBkHint.Text = '建议先测单个身体节点 ID 1 (acc-1lsb)；如需验证 6 节点组保留其余 5 节点，再测 ID 5。'
$lblBkHint.SetBounds(425, 102, 560, 24)
$lblBkHint.ForeColor = [Drawing.Color]::FromArgb(70, 80, 90)
$tabWrite.Controls.AddRange(@($lblBk, $txtBk, $btnBrowseBk, $lblNode, $numNode, $lblWMode, $cmbWMode, $lblBkHint))

$txtWPreview = New-Object Windows.Forms.TextBox
$txtWPreview.Multiline = $true
$txtWPreview.ReadOnly = $true
$txtWPreview.ScrollBars = 'Vertical'
$txtWPreview.Font = New-Object Drawing.Font('Consolas', 9.2)
$txtWPreview.SetBounds(16, 138, 965, 290)
$tabWrite.Controls.Add($txtWPreview)

$chkApply = New-Object Windows.Forms.CheckBox
$chkApply.Text = '我已核对目标设备、备份 SHA-256 与上表量化差异，明确确认执行【本次 ±1 LSB 写入】'
$chkApply.SetBounds(16, 438, 600, 24)
$chkRestore = New-Object Windows.Forms.CheckBox
$chkRestore.Text = '我明确确认执行【本次恢复至原始备份】并核对读回 0 LSB 一致'
$chkRestore.SetBounds(16, 466, 600, 24)
$tabWrite.Controls.AddRange(@($chkApply, $chkRestore))

$btnWPreview = New-Object Windows.Forms.Button
$btnWPreview.Text = '1. 生成预览 (零写入)'
$btnWPreview.SetBounds(16, 502, 165, 38)

$btnWApply = New-Object Windows.Forms.Button
$btnWApply.Text = '2. 执行 ±1 LSB 写入'
$btnWApply.Enabled = $false
$btnWApply.BackColor = [Drawing.Color]::FromArgb(190, 95, 25)
$btnWApply.ForeColor = [Drawing.Color]::White
$btnWApply.FlatStyle = 'Flat'
$btnWApply.SetBounds(190, 502, 175, 38)

$btnWVerify = New-Object Windows.Forms.Button
$btnWVerify.Text = '3. 重启后只读校验'
$btnWVerify.SetBounds(374, 502, 165, 38)

$btnWRestore = New-Object Windows.Forms.Button
$btnWRestore.Text = '4. 恢复至原始备份'
$btnWRestore.Enabled = $false
$btnWRestore.BackColor = [Drawing.Color]::FromArgb(30, 100, 160)
$btnWRestore.ForeColor = [Drawing.Color]::White
$btnWRestore.FlatStyle = 'Flat'
$btnWRestore.SetBounds(548, 502, 165, 38)

$btnWFinal = New-Object Windows.Forms.Button
$btnWFinal.Text = '5. 最终基线校验'
$btnWFinal.SetBounds(722, 502, 165, 38)
$tabWrite.Controls.AddRange(@($btnWPreview, $btnWApply, $btnWVerify, $btnWRestore, $btnWFinal))

$lblWStatus = New-Object Windows.Forms.Label
$lblWStatus.SetBounds(16, 548, 965, 28)
$lblWStatus.Text = '状态: 尚未生成预览（0 字节写入）'
$tabWrite.Controls.Add($lblWStatus)

function Append-Log([string]$msg) {
    $line = "[$(Get-Date -Format 'HH:mm:ss')] $msg`r`n"
    $txtLog.AppendText($line)
}
function Refresh-TaskList {
    $selIdx = if ($listView.SelectedIndices.Count -gt 0) { $listView.SelectedIndices[0] } else { 0 }
    $listView.Items.Clear()
    foreach ($t in $taskList) {
        $st = if ($state.tasks.ContainsKey($t.Id)) { $state.tasks[$t.Id].status } else { '待测' }
        $item = New-Object Windows.Forms.ListViewItem(,[string[]]@($t.Priority, $t.Name, $t.Est, $st))
        $item.Tag = $t
        switch ($st) {
            '已采集' { $item.BackColor = [Drawing.Color]::FromArgb(228, 246, 232) }
            '双算通过' { $item.BackColor = [Drawing.Color]::FromArgb(204, 240, 212) }
            '含低速(诊断)' { $item.BackColor = [Drawing.Color]::FromArgb(255, 240, 210) }
            '失败' { $item.BackColor = [Drawing.Color]::FromArgb(255, 224, 224) }
            '跳过' { $item.ForeColor = [Drawing.Color]::Gray }
        }
        [void]$listView.Items.Add($item)
    }
    if ($listView.Items.Count -gt 0) {
        $listView.Items[[Math]::Min($selIdx, $listView.Items.Count - 1)].Selected = $true
    }
}
function Get-SelectedTask {
    if ($listView.SelectedItems.Count -eq 0) { return $null }
    return $listView.SelectedItems[0].Tag
}
function Update-SelectedPanel {
    $t = Get-SelectedTask
    if (!$t) { return }
    $txtInst.Text = $t.Instructions + "`r`n`r`n说明: " + $t.DoneHint
    if ($t.Goal -gt 0) {
        $progBar.Visible = $true
        $progBar.Maximum = $t.Goal
        $progBar.Value = 0
    } else {
        $progBar.Visible = $false
    }
    if (!$state.activeProcess) {
        $st = if ($state.tasks.ContainsKey($t.Id)) { $state.tasks[$t.Id].status } else { '待测' }
        $banner.BackColor = [Drawing.Color]::FromArgb(230, 238, 248)
        $banner.ForeColor = [Drawing.Color]::FromArgb(25, 55, 95)
        $banner.Text = "$($t.Priority) · $($t.Name) [$st]"
    }
}

$listView.Add_SelectedIndexChanged({ Update-SelectedPanel })
$btnRefreshPort.Add_Click({ Detect-Ports $cmbPort; Append-Log "已刷新串口列表 ($($cmbPort.Items.Count) 个 XR21V1410)" })

$btnStart.Add_Click({
    if ($state.activeProcess) { return }
    $t = Get-SelectedTask
    if (!$t) { return }
    $port = $cmbPort.Text
    if (!$port) {
        [void][System.Windows.Forms.MessageBox]::Show('未检测到 XR21V1410 (Full) 串口，请确认线缆连接并刷新。')
        return
    }
    if ($t.Id -ne 'versions' -and $state.needsRebootAfterVersions) {
        $ans = [System.Windows.Forms.MessageBox]::Show(
            "你刚刚执行过 0xf1 版本读取。原版固件在 0x25/0xf7 后会停留在明文模式，`r`n不重启控制器会导致后续采集超时！`r`n`r`n请问你是否已同时【拔插 USB 线/接收器】并【将控制器断电 5–10 秒后重新上电】？",
            '需要重启控制器',
            [System.Windows.Forms.MessageBoxButtons]::YesNo,
            [System.Windows.Forms.MessageBoxIcon]::Warning)
        if ($ans -ne 'Yes') { return }
        $state.needsRebootAfterVersions = $false
    }
    $outDir = Join-Path $LocalRoot ("$($t.Prefix)-" + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
    $argStr = "--confirmed-full $port --new-directory `"$outDir`" $($t.Flag)"
    $psi = New-Object Diagnostics.ProcessStartInfo
    $psi.FileName = Join-Path $BinDir 'vdrecord.exe'
    $psi.Arguments = $argStr
    $psi.UseShellExecute = $false
    $psi.CreateNoWindow = $true
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true
    $psi.StandardOutputEncoding = [Text.Encoding]::UTF8
    $psi.StandardErrorEncoding = [Text.Encoding]::UTF8
    $proc = New-Object Diagnostics.Process
    $psi.EnvironmentVariables['PATH'] = $env:PATH
    $proc.StartInfo = $psi
    [void]$proc.Start()
    $state.captureOut = $proc.StandardOutput.ReadToEndAsync()
    $state.captureErr = $proc.StandardError.ReadToEndAsync()
    $state.activeProcess = $proc
    $state.activeDir = $outDir
    $state.activeTask = $t.Id
    $state.tasks[$t.Id] = @{ status = '采集中'; dir = $outDir; note = '' }
    Save-SessionState
    Refresh-TaskList
    $btnStart.Enabled = $false
    $btnFinish.Enabled = $true
    $btnCancel.Enabled = $true
    $banner.BackColor = [Drawing.Color]::FromArgb(255, 240, 195)
    $banner.ForeColor = [Drawing.Color]::FromArgb(120, 75, 0)
    $banner.Text = if ($t.Id -like 'gyr*') { '连接中，请保持当前转轴和转速稳定…' } else { '连接中，请先保持设备静止…' }
    Append-Log "启动 $($t.Id): $outDir"
})

$btnFinish.Add_Click({
    if ($state.activeDir -and (Test-Path -LiteralPath $state.activeDir)) {
        New-Item -ItemType File -Force -Path (Join-Path $state.activeDir 'finish') | Out-Null
        Append-Log '已请求正常结束并保存（请待停稳后再操作）'
    }
})
$btnCancel.Add_Click({
    if ($state.activeDir -and (Test-Path -LiteralPath $state.activeDir)) {
        New-Item -ItemType File -Force -Path (Join-Path $state.activeDir 'stop') | Out-Null
        Append-Log '已请求取消本次采集（保留已落盘文件）'
    }
})
$btnSkip.Add_Click({
    $t = Get-SelectedTask
    if (!$t -or $state.activeProcess) { return }
    $state.tasks[$t.Id] = @{ status = '跳过'; dir = ''; note = '操作员跳过/暂缺硬件' }
    Save-SessionState
    Refresh-TaskList
    Append-Log "已标记跳过: $($t.Id)"
})

$btnCompare.Add_Click({
    $t = Get-SelectedTask
    if (!$t -or $state.activeProcess) { return }
    if (!$state.tasks.ContainsKey($t.Id) -or !$state.tasks[$t.Id].dir) {
        [void][System.Windows.Forms.MessageBox]::Show('该项还没有已采集的记录目录。')
        return
    }
    $recDir = $state.tasks[$t.Id].dir
    $vdr = if ($t.Id -eq 'detectDynamic') { Join-Path $recDir 'after.vdr' } else { Join-Path $recDir 'qua.vdr' }
    if (!(Test-Path -LiteralPath $vdr)) {
        [void][System.Windows.Forms.MessageBox]::Show("该项无需或缺少 VDR 文件: $vdr")
        return
    }
    if (!(Test-Path -LiteralPath $Source)) {
        [void][System.Windows.Forms.MessageBox]::Show("未找到隔离对照所需的原版参考目录:`r`n$Source")
        return
    }
    Append-Log "开始离线 MATLAB 双算对照: $($t.Id) ..."
    $state.tasks[$t.Id].status = '对照中'
    Save-SessionState
    Refresh-TaskList
    $form.Cursor = [Windows.Forms.Cursors]::WaitCursor
    try {
        $compareScript = Join-Path $PSScriptRoot 'compare.ps1'
        $toolExe = Join-Path $BinDir 'vdtool.exe'
        $issue = Get-FieldCaptureIssue $t.Id $recDir
        $extra = @{}
        if ($VdwapFile) { $extra.VdwapFile = $VdwapFile }
        if ($issue -and $t.Id -like 'gyr*') {
            $extra.GyrSelection = $true
            $extra.Task = $t.Id
        }
        & $compareScript -Source $Source -Recording $vdr -Tool $toolExe @extra 2>&1 | ForEach-Object {
            Append-Log ([string]$_)
        }
        if ($LASTEXITCODE) { throw "对照未通过 ($LASTEXITCODE)" }
        if ($issue) {
            $state.tasks[$t.Id].status = $issue
            Append-Log "保留采集告警：$issue。诊断对照不能作为校准通过依据。"
        } else {
            $state.tasks[$t.Id].status = '双算通过'
        }
    } catch {
        $state.tasks[$t.Id].status = '对照失败'
        Append-Log "对照失败: $($_.Exception.Message)"
    } finally {
        $form.Cursor = [Windows.Forms.Cursors]::Default
        Save-SessionState
        Refresh-TaskList
    }
})

# 写入页事件
function Update-WriteButtons {
    $hasPreview = ($state.lastPreviewFile -and (Test-Path -LiteralPath $state.lastPreviewFile))
    $btnWApply.Enabled = ($hasPreview -and $chkApply.Checked -and $state.lastApplyToken)
    $btnWRestore.Enabled = ($hasPreview -and $chkRestore.Checked -and $state.lastRestoreToken)
}
$chkApply.Add_CheckedChanged({ Update-WriteButtons })
$chkRestore.Add_CheckedChanged({ Update-WriteButtons })
$btnBrowseBk.Add_Click({
    $dlg = New-Object Windows.Forms.OpenFileDialog
    $dlg.Filter = 'Backup (*.vdbackup)|*.vdbackup|All (*.*)|*.*'
    $dlg.InitialDirectory = $LocalRoot
    if ($dlg.ShowDialog() -eq 'OK') { $txtBk.Text = $dlg.FileName }
})

function Run-WriteTool([string[]]$argList) {
    $exe = Join-Path $BinDir 'vdwritetest.exe'
    $psi = New-Object Diagnostics.ProcessStartInfo
    $psi.FileName = $exe
    $psi.Arguments = ($argList | ForEach-Object { if ($_ -match '\s') { "`"$_`"" } else { $_ } }) -join ' '
    $psi.UseShellExecute = $false
    $psi.CreateNoWindow = $true
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true
    $psi.StandardOutputEncoding = [Text.Encoding]::UTF8
    $psi.StandardErrorEncoding = [Text.Encoding]::UTF8
    $psi.EnvironmentVariables['PATH'] = $env:PATH
    $p = [Diagnostics.Process]::Start($psi)
    $stdout = $p.StandardOutput.ReadToEnd()
    $stderr = $p.StandardError.ReadToEnd()
    $p.WaitForExit()
    return @{ Code = $p.ExitCode; Out = $stdout; Err = $stderr }
}

$btnWPreview.Add_Click({
    $port = $cmbPort.Text
    $bk = $txtBk.Text
    if (!$port -or !(Test-Path -LiteralPath $bk)) {
        [void][System.Windows.Forms.MessageBox]::Show('请先确认串口与有效的 .vdbackup 原始备份。')
        return
    }
    $node = [int]$numNode.Value
    $mode = $cmbWMode.Text
    $outDir = Join-Path $LocalRoot ("writetest-preview-" + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
    $res = Run-WriteTool @('preview', '--confirmed-full', $port, '--backup', $bk, '--node', "$node", '--mode', $mode, '--out-dir', $outDir)
    $txtWPreview.Text = $res.Out + $(if ($res.Err) { "`r`n[ERR] " + $res.Err } else { '' })
    if ($res.Code -eq 0) {
        $state.lastPreviewFile = Join-Path $outDir 'preview.json'
        $state.lastBackupPath = $bk
        $state.lastWriteNode = $node
        $state.lastWriteMode = $mode
        $meta = Get-Content -LiteralPath $state.lastPreviewFile -Raw -Encoding UTF8 | ConvertFrom-Json
        $state.lastApplyToken = [string]$meta.apply_token
        $state.lastRestoreToken = [string]$meta.restore_token
        $chkApply.Checked = $false
        $chkRestore.Checked = $false
        $lblWStatus.Text = "状态: 预览成功（0 字节写入）。请核对差异并手动勾选确认后再执行写入。"
    } else {
        $state.lastPreviewFile = ''
        $state.lastApplyToken = ''
        $state.lastRestoreToken = ''
        $lblWStatus.Text = "状态: 预览失败 (code=$($res.Code))，未写入设备。"
    }
    Update-WriteButtons
})

$btnWApply.Add_Click({
    $port = $cmbPort.Text
    $outDir = Join-Path $LocalRoot ("writetest-apply-" + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
    $res = Run-WriteTool @(
        'apply', '--confirmed-full', $port, '--backup', $state.lastBackupPath,
        '--plan', $state.lastPreviewFile, '--confirm-token', $state.lastApplyToken,
        '--operator-confirmed', 'YES', '--receipt-dir', $outDir
    )
    $txtWPreview.AppendText("`r`n--- APPLY ---`r`n" + $res.Out + $res.Err)
    $chkApply.Checked = $false
    if ($res.Code -eq 0) {
        $lblWStatus.Text = "状态: ±1 LSB 写入并自动读回/retest 通过！请重启控制器电源，然后点【3. 重启后只读校验】。"
        $state.tasks['write-apply'] = @{ status = '通过'; dir = $outDir; note = "$($state.lastWriteMode) node=$($state.lastWriteNode)" }
        Save-SessionState
    } else {
        $lblWStatus.Text = "状态: 写入异常 (code=$($res.Code))！已立即停止，请保留回执与原始备份。"
    }
    Update-WriteButtons
})

$btnWVerify.Add_Click({
    $port = $cmbPort.Text
    if (!$port -or !$state.lastPreviewFile) {
        [void][System.Windows.Forms.MessageBox]::Show('请先完成预览与写入。')
        return
    }
    $outFile = Join-Path $LocalRoot ("writetest-verify-reboot-" + (Get-Date -Format 'yyyyMMdd-HHmmss-fff') + '.json')
    $res = Run-WriteTool @(
        'verify', '--confirmed-full', $port, '--backup', $state.lastBackupPath,
        '--node', "$($state.lastWriteNode)", '--expected', $state.lastPreviewFile, '--out-file', $outFile
    )
    $txtWPreview.AppendText("`r`n--- VERIFY (REBOOT) ---`r`n" + $res.Out + $res.Err)
    if ($res.Code -eq 0 -and $res.Out -match 'READBACK_AFTER_MATCH=TRUE') {
        $lblWStatus.Text = "状态: 重启后只读校验通过（参数已持久生效且未波及其他节点）！请勾选确认并点【4. 恢复至原始备份】。"
        $state.tasks['write-reboot-verify'] = @{ status = '通过'; dir = $outFile; note = 'after matches 0 LSB' }
        Save-SessionState
    } else {
        $lblWStatus.Text = "状态: 重启后校验未匹配 expected_after，请查看详情！"
    }
})

$btnWRestore.Add_Click({
    $port = $cmbPort.Text
    $outDir = Join-Path $LocalRoot ("writetest-restore-" + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
    $res = Run-WriteTool @(
        'restore', '--confirmed-full', $port, '--backup', $state.lastBackupPath,
        '--plan', $state.lastPreviewFile, '--confirm-token', $state.lastRestoreToken,
        '--operator-confirmed', 'YES', '--receipt-dir', $outDir
    )
    $txtWPreview.AppendText("`r`n--- RESTORE ---`r`n" + $res.Out + $res.Err)
    $chkRestore.Checked = $false
    if ($res.Code -eq 0) {
        $lblWStatus.Text = "状态: 恢复并读回/retest 成功！请点击【5. 最终基线校验】确认与原备份 0 LSB 一致。"
        $state.tasks['write-restore'] = @{ status = '通过'; dir = $outDir; note = 'restored to baseline' }
        Save-SessionState
    } else {
        $lblWStatus.Text = "状态: 恢复异常 (code=$($res.Code))！立即停止并保留回执与原始备份。"
    }
    Update-WriteButtons
})

$btnWFinal.Add_Click({
    $port = $cmbPort.Text
    $bk = $txtBk.Text
    if (!$port -or !(Test-Path -LiteralPath $bk)) { return }
    $outFile = Join-Path $LocalRoot ("writetest-verify-baseline-" + (Get-Date -Format 'yyyyMMdd-HHmmss-fff') + '.json')
    $res = Run-WriteTool @(
        'verify', '--confirmed-full', $port, '--backup', $bk,
        '--node', "$([int]$numNode.Value)", '--out-file', $outFile
    )
    $txtWPreview.AppendText("`r`n--- VERIFY (BASELINE) ---`r`n" + $res.Out + $res.Err)
    if ($res.Code -eq 0 -and $res.Out -match 'READBACK_BASELINE_MATCH=TRUE') {
        $lblWStatus.Text = "状态: 最终基线校验通过（全组与原始 .vdbackup 0 LSB 完全一致，闭环完成）！"
        $state.tasks['write-final-baseline'] = @{ status = '通过'; dir = $outFile; note = 'baseline 0 LSB' }
        Save-SessionState
    } else {
        $lblWStatus.Text = "状态: 最终基线校验存在差异，请立即检查！"
    }
})

# 定时器轮询 progress.tsv 与子进程状态
$timer = New-Object Windows.Forms.Timer
$timer.Interval = 200
$timer.Add_Tick({
    $proc = $state.activeProcess
    if (!$proc) { return }
    $dir = $state.activeDir
    $tid = $state.activeTask
    $progPath = Join-Path $dir 'progress.tsv'
    if (Test-Path -LiteralPath $progPath) {
        try {
            $tail = Get-Content -LiteralPath $progPath -Encoding UTF8 -Tail 1 -ErrorAction Stop
            $cols = $tail -split "`t"
            if ($cols.Count -ge 6) {
                $msg = $cols[1]; $rows = [int]$cols[2]; $faces = [int]$cols[3]; $sel = [int]$cols[4]; $init = [int]$cols[5]
                if ($tid -eq 'static') {
                    $progBar.Value = [Math]::Min($progBar.Maximum, $sel)
                    $banner.BackColor = [Drawing.Color]::FromArgb(220, 244, 226)
                    $banner.ForeColor = [Drawing.Color]::FromArgb(20, 95, 45)
                    $banner.Text = "静置采集中: $sel / 1000 行"
                } elseif ($init -lt 200) {
                    $banner.BackColor = [Drawing.Color]::FromArgb(255, 236, 179)
                    $banner.ForeColor = [Drawing.Color]::FromArgb(130, 70, 0)
                    $banner.Text = "初始化 $init / 200 帧（保持当前匀速稳态或静置不动）"
                } else {
                    $progBar.Value = [Math]::Min($progBar.Maximum, $faces)
                    $banner.BackColor = [Drawing.Color]::FromArgb(204, 242, 214)
                    $banner.ForeColor = [Drawing.Color]::FromArgb(15, 95, 40)
                    if ($tid -like 'gyr*') {
                        $banner.Text = "初始化完成！匀速旋转中: $faces / 24 面"
                    } elseif ($msg -match '已收集完成') {
                        $banner.Text = "已完成 $faces / 24 面 — 请换面！"
                    } else {
                        $banner.Text = "已完成 $faces / 24 面 — 保持稳定"
                    }
                }
                $lblLive.Text = "收到 $rows 帧 | 入选 $sel 帧 | $msg"
            } elseif ($cols.Count -ge 3) {
                $banner.BackColor = [Drawing.Color]::FromArgb(215, 238, 250)
                $banner.ForeColor = [Drawing.Color]::FromArgb(20, 70, 110)
                $banner.Text = $cols[1]
                $lblLive.Text = "收到 $($cols[2]) 帧"
            }
        } catch {}
    }
    if ($proc.HasExited) {
        $stdout = $state.captureOut.GetAwaiter().GetResult()
        $stderr = $state.captureErr.GetAwaiter().GetResult()
        $code = $proc.ExitCode
        $proc.Dispose()
        $state.activeProcess = $null
        $btnStart.Enabled = $true
        $btnFinish.Enabled = $false
        $btnCancel.Enabled = $false
        if ($stdout) { Append-Log $stdout.Trim() }
        if ($stderr) { Append-Log "[ERR] $($stderr.Trim())" }
        if ($code -eq 0) {
            $issue = Get-FieldCaptureIssue $tid $dir
            if ($issue) {
                $state.tasks[$tid].status = $issue
                $banner.BackColor = [Drawing.Color]::FromArgb(255, 215, 210)
                $banner.ForeColor = [Drawing.Color]::FromArgb(150, 25, 20)
                $banner.Text = "$issue。记录已保留，请查看日志"
            } elseif ($tid -eq 'versions') {
                $state.needsRebootAfterVersions = $true
                $state.tasks[$tid].status = '通过(需重启)'
                $banner.BackColor = [Drawing.Color]::FromArgb(255, 228, 175)
                $banner.ForeColor = [Drawing.Color]::FromArgb(140, 65, 0)
                $banner.Text = "版本读取完成！请拔插 USB 并重启控制器 5–10 秒"
            } else {
                $state.tasks[$tid].status = '已采集'
                $banner.BackColor = [Drawing.Color]::FromArgb(204, 240, 212)
                $banner.ForeColor = [Drawing.Color]::FromArgb(20, 95, 45)
                $banner.Text = "本项采集完成！可点击【MATLAB 双算对照】"
            }
        } else {
            $state.tasks[$tid].status = '失败'
            $banner.BackColor = [Drawing.Color]::FromArgb(255, 215, 215)
            $banner.ForeColor = [Drawing.Color]::FromArgb(145, 25, 25)
            $banner.Text = "采集未通过或已取消 (code=$code)"
        }
        Save-SessionState
        Refresh-TaskList
    }
})
$timer.Start()

$form.Add_FormClosed({
    $timer.Stop()
    if ($state.activeProcess -and !$state.activeProcess.HasExited -and $state.activeDir) {
        New-Item -ItemType File -Force -Path (Join-Path $state.activeDir 'stop') | Out-Null
    }
})

Detect-Ports $cmbPort
Refresh-TaskList
Update-SelectedPanel
Append-Log "就绪。工具目录: $BinDir"
Append-Log "本地记录目录: $LocalRoot"
[void]$form.ShowDialog()
