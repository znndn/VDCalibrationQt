param([string]$ScriptPath = (Join-Path $PSScriptRoot '..\scripts\field-probe.ps1'))
$ErrorActionPreference = 'Stop'
. $ScriptPath

$script:Pass = 0
$script:Fail = 0
function Assert-Bool([string]$Name, [bool]$Expected, $Actual) {
    if ($Actual -is [bool] -and $Actual -eq $Expected) { $script:Pass++; return }
    $script:Fail++
    Write-Host "FAIL [$Name] expected $Expected, got $Actual"
}
function New-Meta([string]$ApplyTok = 'tok-apply-1', [string]$RestoreTok = 'tok-restore-1') {
    $m = '{"probe_id":"probe-001","backup_sha256":"aaa111bbb222","group_root":5,"group_size":6,"step_field":1,"before":{"5":[],"17":[],"18":[],"19":[],"20":[],"21":[]}}' | ConvertFrom-Json
    $m | Add-Member -NotePropertyName apply_token -NotePropertyValue $ApplyTok
    $m | Add-Member -NotePropertyName restore_token -NotePropertyValue $RestoreTok
    return $m
}
function New-Probe([string]$Phase, $Meta = $null) {
    if ($null -eq $Meta) { $Meta = New-Meta }
    return @{ phase = $Phase; port = 'COM9'; backup = 'fake-backup.json'; node = 5; mode = 'acc-1lsb'; meta = $Meta }
}
function New-Ack([string]$Action) {
    $r = '{"ok":true,"probe_id":"probe-001","backup_sha256":"aaa111bbb222","node_id":5,"group_root":5,"group_size":6,"action":"apply","field":1,"acknowledged":1,"verified":1,"error":""}' | ConvertFrom-Json
    $r.action = $Action
    return $r
}
function New-Check([bool]$Final) {
    $r = New-Ack 'apply'
    $nodes = foreach ($id in 5,17,18,19,20,21) {
        $same = $Final -or $id -ne 5
        @{ id = $id; matches_baseline = $same; diff_fields = [int](!$same) }
    }
    $r | Add-Member -NotePropertyMembers @{
        check = $(if ($Final) { 'baseline' } else { 'after' })
        has_expected = $true
        untouched_nodes_intact = $true
        matches_baseline_all = $Final
        matches_expected_after = !$Final
        nodes = $nodes
    }
    return ($r | ConvertTo-Json -Depth 4 | ConvertFrom-Json)
}
function Act($Probe, [string]$Action, [string]$Port = 'COM9', [string]$Backup = 'fake-backup.json',
             [int]$Node = 5, [string]$Mode = 'acc-1lsb', [bool]$Confirmed = $true, [bool]$Busy = $false) {
    Test-FieldProbeAction -Probe $Probe -Action $Action -Port $Port -Backup $Backup -Node $Node -Mode $Mode -Confirmed $Confirmed -Busy $Busy
}
function Rep($Probe, [string]$Action, $Report, [scriptblock]$Mutate) {
    if ($Mutate) { & $Mutate $Report }
    Test-FieldProbeReport -Probe $Probe -Action $Action -Report $Report
}

# 1. Valid sequence & normal recovery
Assert-Bool 'seq-preview-initial' $true (Act $null 'preview')
Assert-Bool 'seq-preview-again' $true (Act (New-Probe 'previewed') 'preview')
Assert-Bool 'seq-apply-action' $true (Act (New-Probe 'previewed') 'apply')
Assert-Bool 'seq-apply-report' $true (Rep (New-Probe 'previewed') 'apply' (New-Ack 'apply'))
Assert-Bool 'seq-verify-action' $true (Act (New-Probe 'applied') 'verify')
Assert-Bool 'seq-verify-report' $true (Rep (New-Probe 'applied') 'verify' (New-Check $false))
Assert-Bool 'recovery-restore-action' $true (Act (New-Probe 'verified') 'restore')
Assert-Bool 'recovery-restore-report' $true (Rep (New-Probe 'verified') 'restore' (New-Ack 'restore'))
Assert-Bool 'recovery-final-action' $true (Act (New-Probe 'restored') 'final')
Assert-Bool 'recovery-final-report' $true (Rep (New-Probe 'restored') 'final' (New-Check $true))
Assert-Bool 'recovery-preview-complete' $true (Act (New-Probe 'complete') 'preview')

# 2. Wrong stage & unknown action
foreach ($case in @(
    @('apply-null', $null, 'apply'), @('verify-previewed', 'previewed', 'verify'),
    @('restore-previewed', 'previewed', 'restore'), @('restore-applied', 'applied', 'restore'),
    @('final-verified', 'verified', 'final'), @('preview-applied', 'applied', 'preview'),
    @('preview-verified', 'verified', 'preview'), @('preview-restored', 'restored', 'preview'),
    @('unknown-action', 'previewed', 'bogus'))) {
    $pr = if ($null -eq $case[1]) { $null } else { New-Probe $case[1] }
    Assert-Bool "stage-$($case[0])" $false (Act $pr $case[2])
}

# 3. Unchecked confirmation & 4. Read/write busy conflict
Assert-Bool 'unconfirmed-apply' $false (Act (New-Probe 'previewed') 'apply' -Confirmed:$false)
Assert-Bool 'unconfirmed-restore' $false (Act (New-Probe 'verified') 'restore' -Confirmed:$false)
foreach ($a in 'preview','apply','verify','restore','final') {
    $ph = @{ preview='previewed'; apply='previewed'; verify='applied'; restore='verified'; final='restored' }[$a]
    Assert-Bool "busy-$a" $false (Act (New-Probe $ph) $a -Busy:$true)
}

# 5. Port / node / mode / backup drift & bounds
foreach ($case in @(
    @('port-val', @{ Port='COM8' }), @('port-case', @{ Port='com9' }), @('empty-port', @{ Port='' }),
    @('node-val', @{ Node=2 }), @('node-neg', @{ Node=-1 }), @('node-high', @{ Node=17 }),
    @('mode-val', @{ Mode='gyr-1lsb' }), @('mode-case', @{ Mode='ACC-1LSB' }), @('mode-bad', @{ Mode='bad-mode' }),
    @('backup-val', @{ Backup='other.json' }), @('backup-case', @{ Backup='FAKE-BACKUP.JSON' }), @('empty-backup', @{ Backup='' }))) {
    $p = $case[1]
    Assert-Bool "drift-$($case[0])" $false (Act (New-Probe 'previewed') 'apply' @p)
}

# 6. Confirmation reuse & missing tokens
Assert-Bool 'token-missing-apply' $false (Act (New-Probe 'previewed' (New-Meta '' 'tok-restore-1')) 'apply')
Assert-Bool 'token-missing-restore' $false (Act (New-Probe 'verified' (New-Meta 'tok-apply-1' '')) 'restore')
Assert-Bool 'reuse-apply-in-applied' $false (Act (New-Probe 'applied') 'apply')
Assert-Bool 'reuse-restore-in-restored' $false (Act (New-Probe 'restored') 'restore')

# 7. Wrong ACK / receipt & 8. Different preview / hash / group metadata
$pa = New-Probe 'previewed'
Assert-Bool 'ack-null-report' $false (Rep $pa 'apply' $null)
foreach ($case in @(
    @('ack-ok-false', { param($r) $r.ok = $false }), @('ack-ok-nonbool', { param($r) $r.ok = 1 }),
    @('ack-zero', { param($r) $r.acknowledged = 0 }), @('ack-unverified', { param($r) $r.verified = 0 }),
    @('ack-error-text', { param($r) $r.error = 'timeout' }), @('ack-wrong-action', { param($r) $r.action = 'restore' }),
    @('ack-wrong-field', { param($r) $r.field = 2 }), @('hash-probe-id', { param($r) $r.probe_id = 'probe-002' }),
    @('hash-probe-case', { param($r) $r.probe_id = 'PROBE-001' }), @('hash-sha', { param($r) $r.backup_sha256 = 'deadbeef' }),
    @('hash-sha-case', { param($r) $r.backup_sha256 = 'AAA111BBB222' }), @('hash-node-id', { param($r) $r.node_id = 2 }),
    @('hash-group-root', { param($r) $r.group_root = 2 }), @('hash-group-size', { param($r) $r.group_size = 3 }))) {
    Assert-Bool $case[0] $false (Rep $pa 'apply' (New-Ack 'apply') $case[1])
}

# 9. Other node changed after restart (verify)
$pv = New-Probe 'applied'
Assert-Bool 'verify-untouched-false' $false (Rep $pv 'verify' (New-Check $false) { param($r) $r.untouched_nodes_intact = $false })
Assert-Bool 'verify-peer-changed' $false (Rep $pv 'verify' (New-Check $false) { param($r) $r.nodes[1].matches_baseline = $false; $r.nodes[1].diff_fields = 1 })
Assert-Bool 'verify-target-unchanged' $false (Rep $pv 'verify' (New-Check $false) { param($r) $r.nodes[0].matches_baseline = $true; $r.nodes[0].diff_fields = 0 })

# 10. Final baseline mismatch / missing / duplicate member
$pf = New-Probe 'restored'
foreach ($case in @(
    @('final-baseline-false', { param($r) $r.matches_baseline_all = $false }),
    @('final-still-after', { param($r) $r.matches_expected_after = $true }),
    @('final-wrong-check', { param($r) $r.check = 'after' }),
    @('final-no-expected', { param($r) $r.has_expected = $false }),
    @('final-node-diff', { param($r) $r.nodes[0].matches_baseline = $false; $r.nodes[0].diff_fields = 1 }),
    @('final-missing-member', { param($r) $r.nodes = @($r.nodes[0]) }),
    @('final-wrong-member', { param($r) $r.nodes[1].id = 3 }),
    @('final-dup-same-count', { param($r) $r.nodes[1].id = 5 }),
    @('final-dup-extra', { param($r) $r.nodes += $r.nodes[1] }))) {
    Assert-Bool $case[0] $false (Rep $pf 'final' (New-Check $true) $case[1])
}

Assert-Bool 'wrong-stage-report' $false (Rep $pf 'apply' (New-Ack 'apply'))
Assert-Bool 'space-token' $false (Act (New-Probe 'previewed' (New-Meta ' ' 'restore')) 'apply')
Assert-Bool 'same-token' $false (Act (New-Probe 'previewed' (New-Meta 'same' 'same')) 'apply')
Assert-Bool 'string-ack' $false (Rep $pa 'apply' (New-Ack 'apply') { param($r) $r.acknowledged = '1' })
Assert-Bool 'boolean-ack' $false (Rep $pa 'apply' (New-Ack 'apply') { param($r) $r.acknowledged = $true })
Assert-Bool 'string-diff' $false (Rep $pf 'final' (New-Check $true) { param($r) $r.nodes[1].diff_fields = '0' })
$pf.meta.before.PSObject.Properties.Remove('5')
$pf.meta.before | Add-Member -NotePropertyName '7' -NotePropertyValue @()
Assert-Bool 'missing-target' $false (Rep $pf 'final' (New-Check $true) { param($r) $r.nodes[0].id = 7 })
$one = New-Probe 'restored'
$one.node = 1
$one.meta.group_root = 1
$one.meta.group_size = 1
$one.meta.before = '{"1":[]}' | ConvertFrom-Json
$single = New-Check $true
$single.nodes = @($single.nodes[0])
$single.nodes[0].id = 1
$single.group_root = $single.node_id = $single.group_size = 1
Assert-Bool 'single-body-node' $true (Rep $one 'final' $single)

Write-Host "PASS $script:Pass, FAIL $script:Fail"
if ($script:Fail -ne 0) { exit 1 }
