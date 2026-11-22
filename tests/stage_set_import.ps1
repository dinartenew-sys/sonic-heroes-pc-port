param([Parameter(Mandatory=$true)][string]$InspectorPath)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$tempRoot = [IO.Path]::GetFullPath([IO.Path]::GetTempPath())
$scratch = Join-Path $tempRoot ('heroes-stage-set-' + [guid]::NewGuid().ToString('N'))
[IO.Directory]::CreateDirectory($scratch) | Out-Null
$first = Join-Path $scratch 'first.bin'
$second = Join-Path $scratch 'second.json'
$report = Join-Path $scratch 'report.json'
$checks = 0

function Check([bool]$ok, [string]$description) {
    if (-not $ok) { throw $description }
    $script:checks++
}
function PutWord([byte[]]$buffer, [int]$offset, [uint32]$value) {
    for ($i = 0; $i -lt 4; $i++) { $buffer[$offset + $i] = ($value -shr (24 - 8 * $i)) -band 255 }
}
function Run([string[]]$options) {
    & $InspectorPath @options --report $report | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "Stage import failed ($LASTEXITCODE)" }
    Get-Content -Raw -LiteralPath $report | ConvertFrom-Json
}
function RejectedExitCode([string[]]$options) {
    # Windows PowerShell 5.1 reports redirected native stderr as an ErrorRecord.
    $ErrorActionPreference = 'Continue'
    & $InspectorPath @options 2>$null | Out-Null
    return $LASTEXITCODE
}
function Reject([string[]]$options) {
    [IO.File]::WriteAllText($report, 'previous report')
    Check ((RejectedExitCode ($options + @('--report', $report))) -eq 2) 'Invalid import must report a command failure'
    Check ([IO.File]::ReadAllText($report) -ceq 'previous report') 'Failed import published a partial result'
}
try {
    $a = [byte[]]::new(0x18000 + 3 * 36)
    # This non-member has a type, a NaN position and a dangling file index.
    $a[0x29] = 200
    PutWord $a 0 0x7fc00000
    PutWord $a 0x2c ([uint32]::MaxValue)
    $start = 5 * 48
    PutWord $a ($start + 0x18) 2818963455
    PutWord $a ($start + 0x1c) 0x12345678
    PutWord $a ($start + 0x20) 0x712345d6
    PutWord $a ($start + 0x24) 2309737967
    PutWord $a ($start + 0x2c) 2
    $a[$start + 0x2a] = 42
    $last = 2047 * 48
    PutWord $a ($last + 0x18) 1
    PutWord $a ($last + 0x2c) 2
    $a[$last + 0x28] = 200
    $a[$last + 0x2a] = 42
    for ($i = 0; $i -lt 32; $i++) { $a[0x18000 + 2 * 36 + 4 + $i] = $i }
    $b = [byte[]]::new(0x18000 + 2 * 36)
    PutWord $b 0x18 1
    PutWord $b 0x2c 1
    $b[0x2a] = 42
    for ($i = 0; $i -lt 32; $i++) { $b[0x18000 + 36 + 4 + $i] = 255 - $i }
    [IO.File]::WriteAllBytes($first, $a)
    [IO.File]::WriteAllBytes($second, $b)
    $pair = @('--stage-layout', $first, '--stage-layout', $second)
    $r = Run $pair
    Check ($r.format -ceq 'sonic-heroes-windows-stage-set-v1' -and $r.layout_count -eq 2) 'Unexpected stage report'
    Check ($r.object_count -eq 3 -and $r.misc_count -eq 3 -and $r.records.Count -eq 3) 'Unexpected import counts'
    Check (($r.records.slot -join ',') -ceq '0,1,2' -and ($r.records.file_slot -join ',') -ceq '5,2047,0') 'Compaction order differs'
    Check (($r.records.layout_index -join ',') -ceq '0,0,1') 'Source layout provenance differs'
    Check (($r.records.object_id -join ',') -ceq '0,51200,0') 'Selection or list/type endian differs'
    Check (($r.records.misc_slot -join ',') -ceq '1,2,3') 'Repeated references must receive distinct owned settings slots'
    Check (($r.records[0].condition_words -join ',') -ceq '2032354733,2309737967,1898137030,2309737967') 'Runtime condition words differ'
    Check (($r.records[0].serialized_bytes -join ',') -ceq ($a[$start..($start + 47)] -join ',')) 'Source record bytes changed'
    Check (($r.records[0].misc_payload -join ',') -ceq ((0..31) -join ',') -and
           ($r.records[1].misc_payload -join ',') -ceq ((0..31) -join ',') -and
           ($r.records[2].misc_payload -join ',') -ceq ((255..224) -join ',')) 'Settings were not copied per file reference'
    $r = Run ($pair + @('--slot', '2', '--factory', 'sample2', '--ticks', '4'))
    Check ($r.passed -and $r.slot_space -ceq 'compacted stage' -and $r.ticks -eq 4) 'Compacted slot did not execute Sample2'
    Check ($r.communication_count_before -eq 3 -and $r.communication_count_after_end -eq 2 -and
           $r.native_task_allocations -eq $r.native_task_frees -and $r.native_task_outstanding -eq 0) 'Imported task cleanup or communication differs'

    $prefix = Join-Path $scratch 'authored'
    [IO.File]::WriteAllBytes($prefix + '_PB.bin', $a)
    [IO.File]::WriteAllBytes($prefix + '_DB.bin', $b)
    foreach ($variant in 1..5) {
        $layer = [byte[]]::new(0x18000)
        $layer[0x1b] = 1
        $layer[0x29] = $variant
        [IO.File]::WriteAllBytes($prefix + "_P$variant.bin", $layer)
    }
    $select = @('--stage-prefix', $prefix)
    $r = Run ($select + @('--stage-mode', '2'))
    Check ($r.layout_count -eq 2 -and ($r.records.file_slot -join ',') -ceq '5,2047,0') 'A missing team must select the two base files'
    foreach ($team in 0..3) {
        $r = Run ($select + @('--team-index', [string]$team))
        Check ($r.layout_count -eq 3 -and $r.records[-1].object_id -eq 1 + $team) 'Team variant selection differs'
    }
    $r = Run ($select + @('--team-index', '255', '--stage-mode', '2'))
    Check ($r.records[-1].object_id -eq 5) 'Mode 2 must take priority over team kind'
    Reject ($select + @('--team-index', '4'))
    Reject ($select + @('--stage-layout', $first))
    Reject ($pair + @('--team-index', '0'))
    $sparse = Join-Path $scratch 'sparse'
    [IO.File]::WriteAllBytes($sparse + '_P1.bin', $b)
    $r = Run @('--stage-prefix', $sparse, '--team-index', '0')
    Check (($r.files_present -join ',') -ceq 'False,False,True' -and
           $r.object_count -eq 1 -and $r.records[0].layout_index -eq 2) 'Missing named layers must keep their place in stage order'
    Reject @('--stage-prefix', $sparse)
    [IO.File]::WriteAllBytes($sparse + '_DB.bin', [byte[]]::new(1))
    Reject @('--stage-prefix', $sparse, '--team-index', '0')

    $hash = (Get-FileHash -LiteralPath $second).Hash
    Check ((RejectedExitCode ($pair + @('--report', $second))) -eq 2 -and
           (Get-FileHash -LiteralPath $second).Hash -ceq $hash) 'Second input was not protected from overwrite'
    Reject ($pair + @('--stage-layout', $first, '--stage-layout', $second))
    Reject ($pair + @('--input', $first, '--slot', '0', '--factory', 'sample2'))
    Reject ($pair + @('--ticks', '3'))
    Reject @('--stage-layout', $first, '--stage-layout', (Join-Path $scratch 'missing.bin'))
    PutWord $b 0x2c 2
    [IO.File]::WriteAllBytes($second, $b)
    Reject $pair

    $full = [byte[]]::new(0x18000 + 2 * 36)
    for ($slot = 0; $slot -lt 2048; $slot++) { $full[$slot * 48 + 0x1b] = 1 }
    for ($slot = 0; $slot -lt 1023; $slot++) { $full[$slot * 48 + 0x2f] = 1 }
    [IO.File]::WriteAllBytes($first, $full)
    [IO.File]::WriteAllBytes($second, [byte[]]::new(0x18000))
    $r = Run $pair
    Check ($r.object_count -eq 2048 -and $r.misc_count -eq 1023 -and $r.records[-1].file_slot -eq 2047) 'Exact capacities must be accepted'
    Check ($r.records[1022].misc_slot -eq 1023 -and $r.records[1023].misc_slot -eq 0 -and
           $null -eq $r.records[1023].misc_payload) 'Reserved zero settings index differs'
    $full[1023 * 48 + 0x2f] = 1
    [IO.File]::WriteAllBytes($first, $full)
    Reject $pair
    $full[1023 * 48 + 0x2f] = 0
    [IO.File]::WriteAllBytes($first, $full)
    PutWord $b 0x2c 0
    [IO.File]::WriteAllBytes($second, $b)
    Reject $pair
    PutWord $b 0 0x7fc00000
    [IO.File]::WriteAllBytes($second, $b)
    $r = Run @('--stage-layout', $second)
    Check ($r.object_count -eq 1 -and $r.records[0].serialized_bytes[0] -eq 127) 'Import must copy opaque placement bits'
    Reject @('--stage-layout', $second, '--slot', '0', '--factory', 'sample2')

    $generatorFile = Join-Path $scratch 'generator.bin'
    $fixture = [byte[]]::new(0x18000)
    foreach ($slot in 0..2) {
        $offset = 48 * $slot
        PutWord $fixture ($offset + 0x18) 1
        $fixture[$offset + 0x28] = 255
        $fixture[$offset + 0x2b] = 1
    }
    $fixture[0x29] = 240
    $fixture[48 + 0x29] = 254
    $fixture[96 + 0x29] = 255
    PutWord $fixture 48 0x447a0000 # Second object at x = 1000.
    PutWord $fixture (48 + 0x20) 0x02000001
    [IO.File]::WriteAllBytes($generatorFile, $fixture)
    $stage = @('--stage-layout', $generatorFile)
    $generate = $stage + @('--generator', 'shared')
    $r = Run $generate
    Check ($r.format -ceq 'sonic-heroes-windows-stage-generator-v1' -and $r.shutdown_clean -and
           $r.frames.Count -eq 3 -and ($r.frames.visited -join ',') -ceq '0,0,2048') 'Unexpected generator frame report'
    Check (($r.frames[2].requests[0] -join ',') -ceq '0,65520,TObjSystem1' -and
           ($r.frames[2].requests[1] -join ',') -ceq '2,65535,' -and $r.frames[2].requests.Count -eq 2) 'Single leader factory order differs'
    $r = Run ($generate + @('--leader', '0,0,0', '--second-leader', '1e3,0,0', '--game-byte-05', '255', '--ticks', '5'))
    Check ($r.leaders.Count -eq 2 -and $r.game_byte_05 -eq 255 -and $r.frames.Count -eq 5 -and
           ($r.frames[2].requests[1] -join ',') -ceq '1,65534,TObjSample2') 'Second leader or nonzero game byte was ignored'
    Check ($r.slots[0].task -ceq 'TObjSystem1' -and $r.slots[1].task -ceq 'TObjSample2' -and
           $r.slots[0].exec_calls -eq 3 -and $r.slots[1].exec_calls -eq 3 -and
           $null -eq $r.slots[2].task -and $r.shutdown_clean) 'Generator reported the wrong task execution or shutdown'
    Reject ($generate + @('--slot', '0', '--factory', 'sample2'))
    Reject @('--input', $generatorFile, '--generator', 'shared')
    Reject ($stage + @('--generator', 'unknown'))
    Reject ($stage + @('--leader', '0,0,0'))
    Reject ($stage + @('--second-leader', '0,0,0'))
    Reject ($stage + @('--game-byte-05', '1'))
    Reject ($generate + @('--game-byte-05', '256'))
    Reject ($generate + @('--ticks', '33'))
    Reject ($generate + @('--leader', '0,0,0', '--leader', '1,1,1'))
    foreach ($bad in @('1,2', '1,2,3,4', '1;2;3', '1,2,3tail', 'nan,0,0', '0,1e100,0')) {
        Reject ($generate + @('--second-leader', $bad))
    }
    Write-Output "Stage SET import passed $checks checks."
} finally {
    $cleanup = (Resolve-Path -LiteralPath $scratch).Path
    if ([IO.Path]::GetDirectoryName($cleanup) -ne $tempRoot.TrimEnd('\') -or
        [IO.Path]::GetFileName($cleanup) -notmatch '^heroes-stage-set-[a-f0-9]{32}$') { throw 'Unexpected cleanup path' }
    Remove-Item -LiteralPath $cleanup -Recurse -Force
}
