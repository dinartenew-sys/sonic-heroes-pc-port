param([Parameter(Mandatory=$true)][string]$HostPath, [Parameter(Mandatory=$true)][string]$Fixture)
$ErrorActionPreference = 'Stop'
$scratch = Join-Path ([IO.Path]::GetTempPath()) ('heroes-controller-options-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $scratch | Out-Null
$checks = 0
$reports = [System.Collections.Generic.List[string]]::new()
function Run([string[]]$Arguments) {
    $quoted = @($Arguments | ForEach-Object { '"' + $_ + '"' })
    $process = Start-Process -FilePath $HostPath -ArgumentList $quoted -WindowStyle Hidden -PassThru
    if (-not $process.WaitForExit(15000)) { $process.Kill(); throw 'Controller option check did not finish promptly.' }
    return $process.ExitCode
}
function Reject([string[]]$Arguments) {
    if ((Run $Arguments) -eq 0) { throw ('Invalid controller options succeeded: ' + ($Arguments -join ' ')) }
    $script:checks++
}
try {
    $inputHash = (Get-FileHash -LiteralPath $Fixture -Algorithm SHA256).Hash
    Reject @('--self-test','--controller')
    foreach ($invalid in @('-1','4','00','+1','abc','')) { Reject @('--self-test','--controller',$invalid) }
    Reject @('--self-test','--controller','0','--controller','1')
    Reject @('--self-test','--controller','0')
    foreach ($kind in @('model','scene','world','collision','texture')) {
        Reject @(('--' + $kind + '-self-test'),('--' + $kind),$Fixture,'--controller','0')
    }
    Reject @('--controller-camera-self-test')
    Reject @('--controller-camera-self-test','--collision',$Fixture,'--controller','0')
    Reject @('--controller-camera-self-test','--collision',$Fixture,'--collision-self-test')
    foreach ($kind in @('model','scene','world','texture')) {
        Reject @('--controller-camera-self-test','--collision',$Fixture,('--' + $kind),$Fixture)
    }
    # Hidden authored collision previews validate all opt-in slots without
    # requiring foreground focus, connected hardware or interactive input.
    for ($slot = -1; $slot -lt 4; $slot++) {
        $report = Join-Path $scratch ('slot-' + $slot + '.json')
        $reports.Add($report)
        $arguments = @('--collision',$Fixture,'--warp','--frames','2','--report',$report)
        if ($slot -ge 0) { $arguments += @('--controller',[string]$slot) }
        if ((Run $arguments) -ne 0) { throw 'Authored preview failed with a valid controller selection.' }
        $result = Get-Content -LiteralPath $report -Raw | ConvertFrom-Json
        if (-not $result.passed -or $result.frames -ne 2 -or $result.camera_pan_x -ne 0 -or
            $result.camera_pan_y -ne 0 -or $result.camera_pitch_units -ne -4500 -or
            [Math]::Abs($result.camera_distance - 3.2) -gt 0.0001) { throw 'Hidden preview did not remain neutral.' }
        $checks++
    }
    if ((Get-FileHash -LiteralPath $Fixture -Algorithm SHA256).Hash -ne $inputHash) { throw 'Controller option checks changed the fixture.' }
    $checks++
    Write-Output ('Controller host option checks: ' + $checks + ' passed')
} finally {
    foreach ($report in $reports) { if (Test-Path -LiteralPath $report) { Remove-Item -LiteralPath $report -Force } }
    Remove-Item -LiteralPath $scratch
}
