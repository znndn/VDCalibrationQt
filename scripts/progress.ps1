param([string]$Directory,[switch]$Mag)
Add-Type -AssemblyName System.Windows.Forms
$form=New-Object Windows.Forms.Form
$form.Text="VDSuitFull    ACC 出厂采集    只读"
$form.ClientSize=New-Object Drawing.Size(640,310)
$form.StartPosition='CenterScreen'
$form.TopMost=$true
$form.Font=New-Object Drawing.Font('Microsoft YaHei UI',12)
$title=New-Object Windows.Forms.Label
$title.SetBounds(20,16,600,60)
$title.Text='连接中，请静置整套设备'
$title.Font=New-Object Drawing.Font('Microsoft YaHei UI',21)
$progress=New-Object Windows.Forms.ProgressBar
$progress.SetBounds(22,80,596,28)
$progress.Maximum=24
$label=New-Object Windows.Forms.Label
$label.SetBounds(20,122,600,105)
$label.Text='等待初始 200 帧。每面完成后整体换向，保持静止。'
$button=New-Object Windows.Forms.Button
$button.SetBounds(410,242,208,44)
$button.Text='提前停止并保留数据'
$button.Add_Click({$form.Close()})
$form.Controls.AddRange(@($title,$progress,$label,$button))
if($Mag){
    $progress.Visible=$false
    $form.Text='VDSuitFull    MAG    ID 1、4    只读'
    $title.Text='正在连接中...'
    $label.Text='请等待开始倒计时，显示“正在采集数据”后再转动。'
}
$timer=New-Object Windows.Forms.Timer
$timer.Interval=180
$timer.Add_Tick({
    try {
        if(Test-Path "$Directory\ended"){
            $timer.Stop()
            if($Mag){
                $title.Text=if(Test-Path "$Directory\complete"){'数据收集完成!'}else{'采集已停止'}
                $label.Text='请停止转动。'
                $button.Text='关闭'
                return
            }
            $title.Text=if($progress.Value -eq 24){'24 面完成，请停止转动'}else{'录制已停止，请查看记录'}
            $button.Text='关闭'
            return
        }
        if($Mag){
            $v=(Get-Content -LiteralPath "$Directory\progress.tsv" -Encoding UTF8 -Tail 1 -ErrorAction Stop) -split "`t"
            if($v.Count -ge 3){
                $form.Text="VDSuitFull    $($v[0])    ID 1、4    只读"
                $title.Text=$v[1]
                $label.Text=if($v[1].StartsWith("开始倒计时")){'请静置，等待开始。'}elseif($v[0] -eq '出厂 MAG'){'请连续、平稳地转动，逐渐改变转轴。'}else{'按六面分别360°转体旋转，每面5s时间，做完六面'}
            }
            return
        }
        $v=Get-Content -LiteralPath "$Directory\progress.txt" -Encoding UTF8 -ErrorAction Stop
        if($v.Count -lt 4){return}
        $n=[int]$v[0]
        $progress.Value=$n
        $title.Text="已完成 $n / 24 面"
        if($n -ge 24){$title.Text='24 面完成，请停止转动';$button.Text='关闭'}
        elseif($v[3] -match '已收集完成'){ $title.Text+="   请换面" }
        else { $title.Text+="   保持静止" }
        $label.Text=$v[3]+"`n已收到 "+$v[1]+" 帧，入选 "+$v[2]+" 帧。`n换面需改变重力方向，避免只绕竖直轴转动。"
    }catch{}
})
$form.Add_FormClosed({$timer.Stop();if((Test-Path $Directory) -and !(Test-Path "$Directory\ended")){New-Item -ItemType File -Force -Path "$Directory\stop" | Out-Null}})
$timer.Start()
[void]$form.ShowDialog()
