param([Parameter(Mandatory=$true)][string]$HostPath)
$ErrorActionPreference = 'Stop'
$tempRoot = [IO.Path]::GetFullPath([IO.Path]::GetTempPath())
$scratch = Join-Path $tempRoot ('heroes-stage-host-' + [guid]::NewGuid().ToString('N'))
$prefix = Join-Path $scratch 's01'
$baseFile = $prefix + '_PB.bin'
$teamFile = $prefix + '_P1.bin'
$report = Join-Path $scratch 'stage.json'
$capture = Join-Path $scratch 'frame.bmp'
$checks = 0
function Check([bool]$Condition, [string]$Message) {
    if (-not $Condition) { throw $Message }
    $script:checks++
}
function InvokeHost([string[]]$Arguments) {
    # Start-Process joins its argument list on Windows. All quoted path values
    # below are filenames in our private directory, never trailing separators.
    $quoted = foreach ($item in $Arguments) { '"' + $item + '"' }
    $process = Start-Process -FilePath $HostPath -ArgumentList $quoted -WindowStyle Hidden -PassThru
    try {
        $null = $process.Handle
        if (-not $process.WaitForExit(30000)) {
            $process.Kill()
            $process.WaitForExit()
            throw 'Timed out waiting for the bounded Windows stage run.'
        }
        return $process.ExitCode
    } finally { $process.Dispose() }
}
New-Item -ItemType Directory -Path $scratch | Out-Null
try {
    $system = [byte[]]::new(0x18000)
    $system[0x1b] = 1
    $system[0x22] = 4 # Word 2 supplies the permanent range-ignore bit at import.
    $system[0x28] = 0xff
    $system[0x29] = 0xf0
    [IO.File]::WriteAllBytes($baseFile, $system)
    [IO.File]::WriteAllBytes(($prefix + '_DB.bin'), [byte[]]::new(0x18000))
    $sample = [byte[]]::new(0x18000)
    $sample[0x18] = 8 # Generator-only bypass; the SET range check retires Sample2.
    $sample[0x1b] = 1
    $sample[0x28] = 0xff
    $sample[0x29] = 0xfe
    [IO.File]::WriteAllBytes($teamFile, $sample)
    $common = @('--warp', '--stage-prefix', $prefix, '--stage-team', '0')
    foreach ($frames in @(2, 5)) {
        Check ((InvokeHost ($common + @('--frames', "$frames", '--report', $report, '--capture', $capture))) -eq 0) "The $frames-frame stage host failed."
        $r = Get-Content -LiteralPath $report -Raw | ConvertFrom-Json
        $s = $r.stage
        Check ($r.passed -and $r.software_renderer -and $r.width -gt 0 -and $r.height -gt 0) 'D3D11 WARP did not render the stage host.'
        Check ($r.frames -eq $frames -and $s.frames -eq $frames -and $s.shutdown_clean) 'Stage frames, rendered frames or cleanup differ.'
        Check ($s.stage_id -eq 2 -and $s.team -eq 0 -and $s.imported_slots -eq 2) 'The stage did not select both base and team records.'
        Check ($s.leader_position.Count -eq 3 -and $s.leader_history_head -eq $frames) 'The stage did not advance team leader history with its frames.'
        $frameBytes = [IO.File]::ReadAllBytes($capture)
        Check ($frameBytes.Length -gt 54 -and $frameBytes[0] -eq 66 -and $frameBytes[1] -eq 77) 'Interactive pre-Present BMP readback failed.'
        if ($frames -eq 2) {
            Check ($s.requests -eq 0 -and $s.creations -eq 0 -and $s.live_objects -eq 0) 'Generator created before its two startup frames finished.'
        } else {
            Check ($s.requests -eq 2 -and $s.creations -eq 2 -and $s.object_execs -eq 4) 'The shared factories did not create and dispatch the two authored objects.'
            Check ($s.retirements -eq 1 -and $s.live_objects -eq 1) 'Deferred retirement did not remove just the transient Sample2.'
        }
    }
    $before = (Get-FileHash -LiteralPath $teamFile).Hash
    foreach ($extension in @('json', 'bmp')) {
        $alias = Join-Path $scratch ("alias." + $extension)
        New-Item -ItemType HardLink -Path $alias -Target $teamFile | Out-Null
        $output = if ($extension -eq 'json') { '--report' } else { '--capture' }
        Check ((InvokeHost ($common + @('--frames', '1', $output, $alias))) -ne 0) "Accepted a .$extension output linked to the team's input."
        Check ((Get-FileHash -LiteralPath $teamFile).Hash -ceq $before) 'A rejected output changed the SET input.'
    }
    foreach ($invalid in @(@('--stage-team','1'), @('--self-test'), @('--stage-prefix',$prefix))) {
        Check ((InvokeHost ($common + @('--frames','1') + $invalid)) -ne 0) 'Accepted duplicate or conflicting stage options.'
    }
    Write-Output "Windows stage host: $checks checks passed."
} finally {
    $resolved = [IO.Path]::GetFullPath($scratch)
    if ([IO.Path]::GetDirectoryName($resolved) -ine $tempRoot.TrimEnd('\') -or
        [IO.Path]::GetFileName($resolved) -notmatch '^heroes-stage-host-[0-9a-f]{32}$') {
        throw 'Unexpected stage test cleanup directory.'
    }
    Remove-Item -LiteralPath $resolved -Recurse -Force
}
