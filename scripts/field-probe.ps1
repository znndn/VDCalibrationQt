# 纯离线校验。此文件不创建窗口，也不运行任何设备工具。
function Test-FieldProbeAction {
    param([hashtable]$Probe, [string]$Action, [string]$Port, [string]$Backup,
          [int]$Node, [string]$Mode, [bool]$Confirmed, [bool]$Busy)
    if ($Busy -or [string]::IsNullOrWhiteSpace($Port) -or [string]::IsNullOrWhiteSpace($Backup) -or
        $Node -lt 0 -or $Node -gt 16 -or $Mode -cnotin 'acc-1lsb','gyr-1lsb','time-1lsb') { return $false }
    if ($Action -ceq 'preview') { return (!$Probe -or $Probe.phase -in 'previewed','complete') }
    if (!$Probe -or $Port -cne $Probe.port -or $Backup -cne $Probe.backup -or
        $Node -ne $Probe.node -or $Mode -cne $Probe.mode) { return $false }
    $apply = $Probe.meta.apply_token
    $restore = $Probe.meta.restore_token
    $canRestore = ![string]::IsNullOrWhiteSpace($restore) -and $apply -cne $restore
    switch -CaseSensitive ($Action) {
        'apply'   { return ($Probe.phase -eq 'previewed' -and $Confirmed -and $canRestore -and
                            ![string]::IsNullOrWhiteSpace($apply)) }
        'verify'  { return ($Probe.phase -eq 'applied') }
        'restore' { return ($Probe.phase -eq 'verified' -and $Confirmed -and $canRestore) }
        'final'   { return ($Probe.phase -eq 'restored') }
        default   { return $false }
    }
}

function Test-ProbeInteger($Value) {
    return ($Value -is [int] -or $Value -is [long])
}
function Test-FieldProbeReport {
    param([hashtable]$Probe, [string]$Action, $Report)
    $meta = $Probe.meta
    $phase = @{ apply='previewed'; verify='applied'; restore='verified'; final='restored' }[$Action]
    if (!$phase -or $phase -cne $Probe.phase -or !$Report -or !$meta -or !$meta.probe_id -or !$meta.backup_sha256 -or
        !(Test-ProbeInteger $Report.node_id) -or !(Test-ProbeInteger $Report.group_root) -or
        !(Test-ProbeInteger $Report.group_size) -or
        $Report.ok -isnot [bool] -or !$Report.ok -or
        $Report.probe_id -cne $meta.probe_id -or $Report.backup_sha256 -cne $meta.backup_sha256 -or
        $Report.node_id -ne $Probe.node -or $Report.group_root -ne $meta.group_root -or
        $Report.group_size -ne $meta.group_size) { return $false }
    if ($Action -cin 'apply','restore') {
        return ($Report.action -ceq $Action -and (Test-ProbeInteger $Report.field) -and
                (Test-ProbeInteger $Report.acknowledged) -and (Test-ProbeInteger $Report.verified) -and
                $Report.field -eq $meta.step_field -and
                $Report.acknowledged -eq 1 -and $Report.verified -eq 1 -and !$Report.error)
    }
    if ($Action -cnotin 'verify','final' -or $Report.has_expected -isnot [bool] -or !$Report.has_expected -or
        $Report.untouched_nodes_intact -isnot [bool] -or !$Report.untouched_nodes_intact -or
        $Report.matches_baseline_all -isnot [bool] -or $Report.matches_expected_after -isnot [bool]) {
        return $false
    }
    $final = $Action -eq 'final'
    $check = if ($final) { 'baseline' } else { 'after' }
    if ($Report.check -cne $check -or $Report.matches_baseline_all -ne $final -or
        $Report.matches_expected_after -eq $final) { return $false }
    $remaining = @($meta.before.PSObject.Properties.Name)
    if ([string]$Probe.node -cnotin $remaining -or $remaining.Count -ne $meta.group_size -or
        $Report.nodes -isnot [array] -or $Report.nodes.Count -ne $meta.group_size) { return $false }
    foreach ($entry in $Report.nodes) {
        $id = [string]$entry.id
        $changed = !$final -and $id -ceq [string]$Probe.node
        if (!(Test-ProbeInteger $entry.id) -or !(Test-ProbeInteger $entry.diff_fields) -or
            $id -cnotin $remaining -or $entry.matches_baseline -isnot [bool] -or
            $entry.matches_baseline -eq $changed -or $entry.diff_fields -ne [int]$changed) { return $false }
        $remaining = @($remaining | Where-Object { $_ -cne $id })
    }
    return ($remaining.Count -eq 0)
}
