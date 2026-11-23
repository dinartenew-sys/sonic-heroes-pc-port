param([Parameter(Mandatory=$true)][string]$HostPath,
      [Parameter(Mandatory=$true)][string]$FixtureTool)
$ErrorActionPreference = 'Stop'
$tempRoot = [IO.Path]::GetFullPath([IO.Path]::GetTempPath())
$scratch = Join-Path $tempRoot ('heroes-character-stage-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $scratch | Out-Null
try {
    $model = Join-Path $scratch 'authored.dff'
    $clip = Join-Path $scratch 'authored.anm'
    $report = Join-Path $scratch 'report.json'
    & $FixtureTool --write-fixtures $model $clip
    if ($LASTEXITCODE -ne 0) { throw 'Character fixture generation failed' }
    $prefix = Join-Path $scratch 's01'
    [IO.File]::WriteAllBytes(($prefix + '_PB.bin'), [byte[]]::new(0x18000))
    $argsList = @('--warp','--model',$model,'--animation',$clip,'--stage-prefix',$prefix,
                  '--stage-team','0','--frames','8','--report',$report)
    $quoted = foreach ($item in $argsList) { '"' + $item + '"' }
    $hostProcess = Start-Process -FilePath $HostPath -ArgumentList $quoted -WindowStyle Hidden -PassThru
    try {
        $null = $hostProcess.Handle
        if (!$hostProcess.WaitForExit(30000)) { $hostProcess.Kill(); $hostProcess.WaitForExit(); throw 'Stage host timed out' }
        if ($hostProcess.ExitCode -ne 0) { throw ('Stage host failed: ' + (Get-Content -LiteralPath $report -Raw)) }
    } finally { $hostProcess.Dispose() }
    $r = Get-Content -LiteralPath $report -Raw | ConvertFrom-Json
    if (!$r.passed -or !$r.software_renderer -or !$r.stage.shutdown_clean -or
        $r.stage.frames -ne 8 -or $r.frames -ne 8 -or $r.animation_sampled_frames -ne 8 -or
        $r.animation_bones -ne 2 -or $r.animation_tracks -ne 2 -or
        [Math]::Abs($r.animation_final_seconds - 7.0/60.0) -gt 0.00001 -or
        $r.animation_moved_vertices -lt 1 -or !$r.animation_pixels_compared -or
        $r.animation_changed_pixels -lt 16 -or $r.colored_pixels -lt 64) {
        throw ('Animated stage report disagrees with authored scene: ' + (Get-Content -LiteralPath $report -Raw))
    }
    Write-Output "Animated two-bone character advanced with all eight stage frames; $($r.animation_changed_pixels) pixels changed."
} finally {
    $target = [IO.Path]::GetFullPath($scratch)
    if ([IO.Path]::GetDirectoryName($target) -eq $tempRoot.TrimEnd('\') -and
        [IO.Path]::GetFileName($target) -match '^heroes-character-stage-[0-9a-f]{32}$') {
        Remove-Item -LiteralPath $target -Recurse -Force
    }
}
