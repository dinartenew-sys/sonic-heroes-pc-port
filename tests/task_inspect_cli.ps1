param([Parameter(Mandatory=$true)][string]$InspectorPath)
$ErrorActionPreference='Stop'
$scratch=Join-Path ([IO.Path]::GetTempPath()) ('heroes-task-inspect-'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $scratch | Out-Null
$report=Join-Path $scratch 'report.json'
$other=Join-Path $scratch 'must-not-exist.json'
$stdout=Join-Path $scratch 'stdout.txt'
$stderr=Join-Path $scratch 'stderr.txt'
$linked=Join-Path $scratch 'linked-report.json'
$protected=Join-Path $scratch 'protected.json'
$moduleAlias=Join-Path $scratch 'module-alias.json'
$directoryReport=Join-Path $scratch 'directory.json'
$junction=Join-Path $scratch 'junction'
$reparseTarget=Join-Path $scratch 'reparse-target'
$checks=0
function Check([bool]$Condition,[string]$Message){if(-not $Condition){throw $Message};$script:checks++}
function Quote([string]$Value){return '"'+$Value+'"'}
function InvokeInspect([string[]]$Arguments){
    $process=Start-Process -FilePath $InspectorPath -ArgumentList $Arguments -WindowStyle Hidden -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr
    $null=$process.Handle
    if(-not $process.WaitForExit(10000)){$process.Kill();throw 'Bounded task diagnostic did not finish promptly.'}
    $process.WaitForExit()
    return $process.ExitCode
}
function ValidateReport([int]$Cycles){
    $result=Get-Content -LiteralPath $report -Raw|ConvertFrom-Json
    Check ($result.format -ceq 'sonic-heroes-windows-task-v1' -and $result.passed -and $result.cycles -eq $Cycles -and $result.failures.Count -eq 0) 'Task report schema, status, cycles or failures differ.'
    Check ($result.source_pin.commit -ceq '2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208' -and $result.source_pin.path -ceq 'src/game/Task.cpp' -and $result.source_pin.sha256_utf8_lf -ceq '3cef6b7f7a5e4e67877b14037258679473d41f5563d1f345f929764fb648e505') 'Task report source pin differs.'
    Check ($result.adaptation -ceq 'native C++ semantic adaptation; authored diagnostic tasks; no GameCube ABI or gameplay claim' -and $result.authored_task_count -eq 5 -and $result.initial_sentinel_and_roots -eq 12) 'Task report omitted its authored/native scope.'
    Check ($result.task_storage_api -ceq 'real Microsoft CRT _aligned_malloc/_aligned_free' -and $result.clock_api -ceq 'real Windows QueryPerformanceCounter/QueryPerformanceFrequency') 'Task report host-service identity differs.'
    Check ($result.timing_units -ceq 'host elapsed microseconds; not FPS or retail timing units' -and $result.allocation_scope -ceq 'native task object storage only; not an all-process leak check') 'Task report overstates timing or allocation scope.'
    Check ($result.native_task_allocations -eq 29 -and $result.native_task_frees -eq 29 -and $result.native_task_outstanding -eq 0 -and $result.native_task_outstanding_bytes -eq 0 -and $result.native_task_invalid_frees -eq 0 -and $result.native_task_allocation_failures -eq 0 -and $result.tracking_errors -eq 0) 'Real task allocation accounting did not balance.'
    Check ($result.counter_frequency_hz -gt 0 -and $result.counter_samples -eq 2*(5*$Cycles+5) -and $result.counter_failures -eq 0) 'Task report lacks the expected real counter samples/frequency.'
    Check ($result.pause_selection_verified -and $result.continue_verified -and $result.source_alive_after_kill_a -eq $false -and $result.source_alive_after_kill_child -eq $false -and $result.stale_tasks_rejected -and $result.reset_retention_verified -and $result.shutdown_idempotent -and $result.epoch_changed -and $result.old_roots_rejected -and $result.second_epoch -gt $result.first_epoch) 'Task lifecycle/root checks differ.'
    Check (($result.destructor_trace -join ',') -ceq '1,2,3,4,5') 'Actual authored destructor order differs.'
    $counts=@($result.object_counts|ForEach-Object{$_.count})
    Check (($result.object_counts.phase -join ',') -ceq 'initialized,populated,after_kill,after_reset,shutdown,reinitialized,final' -and ($counts -join ',') -ceq '12,17,15,14,0,12,0') 'Actual task object counts differ.'
    Check ($result.runs.Count -eq 5*$Cycles+5) 'Task pass count differs.'
    $passNames=@('Exec','Disp','TDisp','PDisp','ImmAftSetRaster')
    $index=0
    for($cycle=1;$cycle -le $Cycles;$cycle++){
        foreach($pass in $passNames){
            $row=$result.runs[$index++]
            Check ($row.phase -ceq 'cycle' -and $row.cycle -eq $cycle -and $row.pass -ceq $pass -and $row.callbacks -eq 16 -and $row.object_count -eq 17 -and ($row.authored_trace -join ',') -ceq '4,1,2,3,5') 'Actual virtual callback pass ordering/count differs.'
        }
    }
    $phases=@('mask_suppressed','mask_restored','pause_selected','continue_selected','kill_exec')
    $traces=@('4,5','4,1,2,3,5','4,1,2,3,5','4,1,2,3,5','4,3,5')
    $callbacks=@(12,16,9,16,14)
    for($extra=0;$extra -lt $phases.Count;$extra++){
        $row=$result.runs[$index++]
        $objects=if($extra -eq 4){15}else{17}
        Check ($row.phase -ceq $phases[$extra] -and $row.cycle -eq 0 -and $row.pass -ceq 'Exec' -and $row.callbacks -eq $callbacks[$extra] -and $row.object_count -eq $objects -and ($row.authored_trace -join ',') -ceq $traces[$extra]) 'Actual mask/pause/kill execution differs.'
    }
    foreach($row in $result.runs){
        Check ($row.status -ceq 'none' -and $row.timing_available -and $row.elapsed_microseconds -ge 0 -and $row.task_nest_after -eq 0 -and $row.trace_matches -and $row.work -gt 0 -and $row.work -le 1024 -and $row.max_depth -gt 0 -and $row.max_depth -le 8) 'Task pass status, actual timing, work/depth bound or restored TaskNest differs.'
    }
}
try{
    $moduleHash=(Get-FileHash -LiteralPath $InspectorPath -Algorithm SHA256).Hash
    Check ((InvokeInspect @('--report',(Quote $report))) -eq 0) ('Default real task diagnostic failed: '+[IO.File]::ReadAllText($stderr))
    ValidateReport 3
    foreach($cycles in @(1,32)){
        Check ((InvokeInspect @('--report',(Quote $report),'--cycles',([string]$cycles))) -eq 0) ('Bounded real task diagnostic failed: '+[IO.File]::ReadAllText($stderr))
        ValidateReport $cycles
    }
    Check (@(Get-ChildItem -LiteralPath $scratch -Filter '*.tmp-*').Count -eq 0) 'Successful atomic report write left temporary files.'
    $reportHash=(Get-FileHash -LiteralPath $report -Algorithm SHA256).Hash
    $badArguments=@(
        ,@('--cycles','1'),
        ,@('--report',(Quote $report),'--cycles','0'),
        ,@('--report',(Quote $report),'--cycles','33'),
        ,@('--report',(Quote $report),'--cycles','999999999999999999999'),
        ,@('--report',(Quote $report),'--cycles','-1'),
        ,@('--report',(Quote $report),'--cycles','+1'),
        ,@('--report',(Quote $report),'--cycles','1x'),
        ,@('--report',(Quote $report),'--cycles','1.0'),
        ,@('--report',(Quote $report),'--cycles','" 1"'),
        ,@('--report',(Quote $report),'--cycles','""'),
        ,@('--report',(Quote $report),'--cycles','1','--cycles','2'),
        ,@('--report',(Quote $report),'--unknown','1'),
        ,@('--report',(Quote $report),'--cycles'),
        ,@('--report'),
        ,@('--report',(Quote $report),'--report',(Quote $other)),
        ,@('--report','""','--report',(Quote $other)),
        ,@('--report','""'),
        ,@('--report',(Quote (Join-Path $scratch 'invalid.txt')))
    )
    foreach($arguments in $badArguments){Check ((InvokeInspect $arguments) -eq 2) 'Invalid/duplicate/empty task diagnostic options were accepted.'}
    Check (-not (Test-Path -LiteralPath $other)) 'Duplicate report options created an unexpected report.'
    Check (-not (Test-Path -LiteralPath (Join-Path $scratch 'invalid.txt'))) 'Rejected extension created an output.'
    Check ((Get-FileHash -LiteralPath $report -Algorithm SHA256).Hash -eq $reportHash) 'Rejected task options replaced an earlier report.'
    [IO.File]::WriteAllText($protected,'authored-protected-report')
    $protectedHash=(Get-FileHash -LiteralPath $protected -Algorithm SHA256).Hash
    New-Item -ItemType HardLink -Path $linked -Target $protected|Out-Null
    Check ((InvokeInspect @('--report',(Quote $linked))) -eq 2) 'Task diagnostic replaced a linked report.'
    Check ((Get-FileHash -LiteralPath $protected -Algorithm SHA256).Hash -eq $protectedHash) 'Rejected task output modified linked bytes.'
    New-Item -ItemType HardLink -Path $moduleAlias -Target $InspectorPath|Out-Null
    Check ((InvokeInspect @('--report',(Quote $moduleAlias))) -eq 2) 'Task diagnostic replaced a running executable alias.'
    Check ((Get-FileHash -LiteralPath $InspectorPath -Algorithm SHA256).Hash -eq $moduleHash) 'Task diagnostic modified its executable.'
    New-Item -ItemType Directory -Path $directoryReport|Out-Null
    Check ((InvokeInspect @('--report',(Quote $directoryReport))) -eq 2) 'Task diagnostic accepted a directory as its report.'
    New-Item -ItemType Directory -Path $reparseTarget|Out-Null
    New-Item -ItemType Junction -Path $junction -Target $reparseTarget|Out-Null
    Check ((InvokeInspect @('--report',(Quote (Join-Path $junction 'report.json')))) -eq 2) 'Task diagnostic traversed a junction output path.'
    Check (@(Get-ChildItem -LiteralPath $reparseTarget).Count -eq 0) 'Rejected reparse output wrote into its target.'
    Check (@(Get-ChildItem -LiteralPath $scratch -Filter '*.tmp-*').Count -eq 0) 'Rejected output left temporary files.'
    Write-Output ('Task diagnostic CLI: '+$checks+' checks passed; real native task storage and QPC, default/1/32 cycles, actual callback/destructor traces and protected output paths.')
}finally{
    foreach($path in @($moduleAlias,$linked,$protected,$report,$other,$stdout,$stderr,$directoryReport,$junction,$reparseTarget)){
        if(Test-Path -LiteralPath $path){Remove-Item -LiteralPath $path -Force}
    }
    Remove-Item -LiteralPath $scratch
}
