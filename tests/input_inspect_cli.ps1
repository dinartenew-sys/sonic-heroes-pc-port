param([Parameter(Mandatory=$true)][string]$InspectorPath)
$ErrorActionPreference='Stop'
$scratch=Join-Path ([IO.Path]::GetTempPath()) ('heroes-input-inspect-'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $scratch | Out-Null
$report=Join-Path $scratch 'report.json'
$other=Join-Path $scratch 'must-not-exist.json'
$stdout=Join-Path $scratch 'stdout.txt'
$stderr=Join-Path $scratch 'stderr.txt'
$linked=Join-Path $scratch 'linked-report.json'
$protected=Join-Path $scratch 'protected.json'
$moduleAlias=Join-Path $scratch 'module-alias.json'
$checks=0
function Check([bool]$Condition,[string]$Message){if(-not $Condition){throw $Message};$script:checks++}
function Quote([string]$Value){return '"'+$Value+'"'}
function InvokeInspect([string[]]$Arguments){
    $process=Start-Process -FilePath $InspectorPath -ArgumentList $Arguments -WindowStyle Hidden -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr
    try {
        # Hold the process handle before waiting, as the stage harnesses do.
        # Fast diagnostic exits must still leave a valid exit-code observation.
        $null=$process.Handle
        if(-not $process.WaitForExit(10000)){
            $process.Kill(); $process.WaitForExit()
            throw ('Bounded input diagnostic timed out: '+($Arguments -join ' ')+'; stderr: '+[IO.File]::ReadAllText($stderr))
        }
        return $process.ExitCode
    } finally { $process.Dispose() }
}
function IsEmptyFailurePad($Pad,[int]$Error){
    return $Pad.error -eq $Error -and $Pad.buttons -eq 0 -and $Pad.stick_x -eq 0 -and $Pad.stick_y -eq 0 -and $Pad.substick_x -eq 0 -and $Pad.substick_y -eq 0 -and $Pad.trigger_left -eq 0 -and $Pad.trigger_right -eq 0 -and $Pad.analog_a -eq 0 -and $Pad.analog_b -eq 0 -and $Pad.reserved -eq 0
}
try{
    $moduleHash=(Get-FileHash -LiteralPath $InspectorPath -Algorithm SHA256).Hash
    $exit=InvokeInspect @('--report',(Quote $report),'--samples','3','--interval-ms','0')
    Check ($exit -eq 0) ('Real input diagnostic failed: '+[IO.File]::ReadAllText($stderr))
    $result=Get-Content -LiteralPath $report -Raw|ConvertFrom-Json
    Check ($result.format -ceq 'sonic-heroes-windows-input-v1' -and $result.passed -and $result.sample_count -eq 3 -and $result.slots_per_sample -eq 4 -and $result.samples.Count -eq 3) 'Input report header/schema/count differs.'
    Check ($result.mapping_policy -ceq 'named-buttons-axis-divide-256-no-y-flip-v1' -and $result.normalizer -ceq 'unchanged reconstructed original PADClamp') 'Input report omitted its explicit mapping/normalization policies.'
    $connected=0;$disconnected=0;$otherErrors=0;$lastElapsed=-1
    foreach($sample in $result.samples){
        Check ($sample.slots.Count -eq 4 -and $sample.elapsed_ms -ge $lastElapsed) 'Input report slots or monotonic sample time differs.'
        $lastElapsed=$sample.elapsed_ms
        for($slot=0;$slot -lt 4;$slot++){
            $row=$sample.slots[$slot];$raw=$row.raw;$mapped=$row.mapped;$normalized=$row.normalized
            Check ($row.slot -eq $slot) 'Input slot order differs.'
            if($raw.status -eq 0){
                $connected++
                Check ($mapped.error -eq 0 -and $mapped.stick_x -eq [Math]::Truncate($raw.left_x/256.0) -and $mapped.stick_y -eq [Math]::Truncate($raw.left_y/256.0) -and $mapped.substick_x -eq [Math]::Truncate($raw.right_x/256.0) -and $mapped.substick_y -eq [Math]::Truncate($raw.right_y/256.0)) 'Real connected axes differ from declared mapping.'
                Check ($mapped.trigger_left -eq $raw.trigger_left -and $mapped.trigger_right -eq $raw.trigger_right -and $mapped.analog_a -eq 0 -and $mapped.analog_b -eq 0) 'Real connected trigger/face policy differs.'
                Check ($normalized.error -eq 0 -and [Math]::Abs($normalized.stick_x) -le 72 -and [Math]::Abs($normalized.stick_y) -le 72 -and [Math]::Abs($normalized.substick_x) -le 59 -and [Math]::Abs($normalized.substick_y) -le 59 -and $normalized.trigger_left -le 150 -and $normalized.trigger_right -le 150 -and $normalized.buttons -eq $mapped.buttons) 'Real connected normalization fields violate the source contract.'
            }else{
                $padError=if($raw.status -eq 1167){$disconnected++;-1}else{$otherErrors++;-3}
                Check ($raw.packet_number -eq 0 -and $raw.buttons -eq 0 -and $raw.left_x -eq 0 -and $raw.left_y -eq 0 -and $raw.right_x -eq 0 -and $raw.right_y -eq 0 -and $raw.trigger_left -eq 0 -and $raw.trigger_right -eq 0) 'Failed real poll exposed stale/undefined XInput fields.'
                Check (IsEmptyFailurePad $mapped $padError) 'Failed real poll exposed mapped controls or the wrong error kind.'
                Check (IsEmptyFailurePad $normalized $padError) 'Original normalizer changed a failed channel.'
            }
        }
    }
    Check ($result.connected_observations -eq $connected -and $result.disconnected_observations -eq $disconnected -and $result.other_error_observations -eq $otherErrors -and ($connected+$disconnected+$otherErrors) -eq 12) 'Input observation totals disagree with actual rows.'
    $reportHash=(Get-FileHash -LiteralPath $report -Algorithm SHA256).Hash
    $badArguments=@(
        ,@('--report',(Quote $report),'--samples','0'),
        ,@('--report',(Quote $report),'--samples','121'),
        ,@('--report',(Quote $report),'--samples','999999999999999999999'),
        ,@('--report',(Quote $report),'--interval-ms','1001'),
        ,@('--report',(Quote $report),'--samples','120','--interval-ms','1000'),
        ,@('--report',(Quote $report),'--samples','-1'),
        ,@('--report',(Quote $report),'--samples','1x'),
        ,@('--report',(Quote $report),'--samples','1','--samples','2'),
        ,@('--report',(Quote $report),'--interval-ms','0','--interval-ms','1'),
        ,@('--report',(Quote $report),'--unknown','1'),
        ,@('--report',(Quote $report),'--samples'),
        ,@('--report',(Quote $report),'--report',(Quote $other)),
        ,@('--report','""','--report',(Quote $other)),
        ,@('--report','""'),
        ,@('--report',(Quote (Join-Path $scratch 'invalid.txt')))
    )
    foreach($arguments in $badArguments){Check ((InvokeInspect $arguments) -eq 2) 'Invalid/duplicate/empty diagnostic options were accepted.'}
    Check (-not (Test-Path -LiteralPath $other)) 'Duplicate empty report options created a report.'
    Check ((Get-FileHash -LiteralPath $report -Algorithm SHA256).Hash -eq $reportHash) 'Rejected diagnostic options replaced an earlier report.'
    [IO.File]::WriteAllText($protected,'authored-protected-report')
    $protectedHash=(Get-FileHash -LiteralPath $protected -Algorithm SHA256).Hash
    New-Item -ItemType HardLink -Path $linked -Target $protected|Out-Null
    Check ((InvokeInspect @('--report',(Quote $linked))) -eq 2) 'Diagnostic replaced a linked report.'
    Check ((Get-FileHash -LiteralPath $protected -Algorithm SHA256).Hash -eq $protectedHash) 'Rejected diagnostic report modified linked bytes.'
    New-Item -ItemType HardLink -Path $moduleAlias -Target $InspectorPath|Out-Null
    Check ((InvokeInspect @('--report',(Quote $moduleAlias))) -eq 2) 'Diagnostic report replaced a running executable alias.'
    Check ((Get-FileHash -LiteralPath $InspectorPath -Algorithm SHA256).Hash -eq $moduleHash) 'Diagnostic modified its executable.'
    Write-Output ('Input diagnostic CLI: '+$checks+' checks passed; '+$connected+' connected and '+$disconnected+' disconnected actual observations.')
}finally{
    foreach($path in @($moduleAlias,$linked,$protected,$report,$other,$stdout,$stderr)){if(Test-Path -LiteralPath $path){Remove-Item -LiteralPath $path -Force}}
    Remove-Item -LiteralPath $scratch
}
