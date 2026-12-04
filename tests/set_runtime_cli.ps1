param([Parameter(Mandatory=$true)][string]$InspectorPath)
$ErrorActionPreference='Stop'
$scratch=Join-Path ([IO.Path]::GetTempPath()) ('heroes-set-runtime-'+[guid]::NewGuid().ToString('N'))
$scratchAbsolute=[IO.Path]::GetFullPath($scratch)
$tempAbsolute=[IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\')+'\'
if(-not $scratchAbsolute.StartsWith($tempAbsolute,[StringComparison]::OrdinalIgnoreCase)){throw 'Unexpected temporary directory.'}
New-Item -ItemType Directory -Path $scratch | Out-Null
$inputFile=Join-Path $scratch 'authored.bin'
$report=Join-Path $scratch 'report.json'
$stdout=Join-Path $scratch 'stdout.txt'
$stderr=Join-Path $scratch 'stderr.txt'
$checks=0
function Check([bool]$Condition,[string]$Message){if(-not $Condition){throw $Message};$script:checks++}
function Quote([string]$Value){return '"'+$Value+'"'}
function Word([byte[]]$Bytes,[int]$Offset,[uint32]$Value){
    for($part=0;$part -lt 4;$part++){$Bytes[$Offset+$part]=[byte](($Value -shr ((3-$part)*8)) -band 255)}
}
function Single([byte[]]$Bytes,[int]$Offset,[single]$Value){
    $word=[BitConverter]::ToUInt32([BitConverter]::GetBytes($Value),0)
    Word $Bytes $Offset $word
}
function InvokeInspect([string[]]$Arguments){
    $process=Start-Process -FilePath $InspectorPath -ArgumentList $Arguments -WindowStyle Hidden -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr
    $null=$process.Handle
    if(-not $process.WaitForExit(15000)){$process.Kill();throw 'Bounded SET diagnostic did not finish promptly.'}
    $process.WaitForExit()
    return $process.ExitCode
}
try{
    $bytes=[byte[]]::new(0x18024)
    $first=499*0x30
    Single $bytes $first 7
    Single $bytes ($first+4) -2
    Single $bytes ($first+8) 8
    Word $bytes ($first+0x0c) 1
    Word $bytes ($first+0x10) 4294966386
    Word $bytes ($first+0x14) 4294967293
    Word $bytes ($first+0x18) 0x15
    Word $bytes ($first+0x1c) 0x10203040
    Word $bytes ($first+0x20) 0x50607080
    Word $bytes ($first+0x24) 2426450112
    $bytes[$first+0x2a]=42
    # Condition-bit membership is deliberately independent of list/type: slot499
    # has both zero; a later serialized-present slot shares its communication ID.
    $last=2047*0x30
    Word $bytes ($last+0x18) 1
    $bytes[$last+0x28]=2
    $bytes[$last+0x2a]=42
    Word $bytes 0 0x7fc00000
    Word $bytes 0x2c 4294967295
    [IO.File]::WriteAllBytes($inputFile,$bytes)
    $originalHash=(Get-FileHash -LiteralPath $inputFile -Algorithm SHA256).Hash
    $base=@('--input',(Quote $inputFile),'--slot','499','--factory','sample2','--report',(Quote $report))
    foreach($ticks in @(3,1,1024)){
        $arguments=$base
        if($ticks -ne 3){$arguments+=@('--ticks',[string]$ticks)}
        Check ((InvokeInspect $arguments) -eq 0) ('SET scenario failed: '+(Get-Content $stderr -Raw))
        $r=Get-Content -LiteralPath $report -Raw|ConvertFrom-Json
        Check ($r.format -ceq 'sonic-heroes-windows-set-runtime-v1' -and $r.passed -and $r.slot -eq 499 -and $r.ticks -eq $ticks) 'SET diagnostic schema or requested scenario differs.'
        Check ($r.source_commit -ceq 'c1a87472d74ce6a82051d9340e4c4f1e32276c53' -and $r.factory -ceq 'sample2') 'Original source pin/factory differs.'
        Check ($r.activation_policy -ceq 'explicit host factory; existing condition bit 1 required; no serialized mapping' -and $r.scope -ceq 'native semantic adaptation of TObjSetObj and TObjSample2; no running stage or GameCube ABI claim' -and $r.range_input_policy -ceq 'authored owned player history centered on selected placement; no live players') 'SET diagnostic omitted its explicit host input/activation scope.'
        Check ($r.native_task_allocations -eq 13 -and $r.native_task_frees -eq 13 -and $r.native_task_outstanding -eq 0 -and $r.native_task_invalid_frees -eq 0 -and $r.set_live_tasks_final -eq 0 -and $r.set_work_bytes_final -eq 0) 'Actual native task/work ownership did not balance.'
        Check ($r.counter_frequency_hz -gt 0 -and $r.counter_samples -eq 2*($ticks+6) -and $r.timing_units -ceq 'host elapsed microseconds, not FPS or original units') 'SET scenario did not use the expected actual QPC samples.'
        Check ($r.communication_id -eq 42 -and $r.communication_count_before -eq 2 -and $r.communication_count_after_end -eq 1) 'Communication did not include the zero-type member and remove it on End.'
        Check (($r.observations.phase -join ',') -ceq 'before_factory,bound,after_ticks,after_set_end,deferred_kill,destroyed') 'SET lifecycle observations differ.'
        Check (($r.observations.task_count -join ',') -ceq '12,13,13,13,13,12') 'Native Sample2 lifecycle object counts differ.'
        Check (($r.observations.work_bytes -join ',') -ceq '0,8,8,0,0,0') 'OriginalWork allocation/End cleanup differs.'
        $flags=@(21,19,19,0,4,0)
        for($index=0;$index -lt 6;$index++){
            $row=$r.observations[$index]
            Check ($row.conditions[0] -eq $flags[$index] -and $row.conditions[1] -eq 0x10203040 -and $row.conditions[2] -eq 0x50607080 -and $row.conditions[3] -eq [uint32]2426450112) 'Source condition flags or untouched condition words differ.'
        }
        $normal=$r.observations[2]
        Check (($normal.sample_position -join ',') -ceq '7,-2,8' -and $normal.sample_angles[0] -eq 1 -and $normal.sample_angles[1] -eq (-910+910*$ticks) -and $normal.sample_angles[2] -eq -3 -and $normal.sample_exec_calls -eq $ticks) 'Actual source-adapted Sample2 position/angle/Exec output differs.'
        Check ($r.observations[3].task_live -and -not $r.observations[3].source_associated -and $r.observations[4].task_live -and -not $r.observations[5].task_live) 'SetEnd incorrectly killed the task or deferred kill failed.'
        Check ($r.runs.Count -eq $ticks+6) 'SET callback pass count differs.'
        for($index=0;$index -lt $r.runs.Count;$index++){
            $row=$r.runs[$index]
            Check ($row.timing_available -and $row.work -gt 0 -and $row.work -le 1024 -and $row.elapsed_microseconds -ge 0) 'SET callback result lacks bounded successful actual timing/work.'
        }
        Check ($r.runs[0].phase -ceq 'normal' -and $r.runs[0].pass -ceq 'Exec' -and $r.runs[$ticks].pass -ceq 'Disp' -and $r.runs[$ticks+1].pass -ceq 'TDisp' -and $r.runs[$ticks+2].pass -ceq 'PDisp' -and $r.runs[$ticks+3].pass -ceq 'ImmAftSetRaster' -and $r.runs[$ticks+4].phase -ceq 'mark_kill' -and $r.runs[$ticks+4].callbacks -eq 1 -and $r.runs[$ticks+5].phase -ceq 'consume_kill' -and $r.runs[$ticks+5].callbacks -eq 0) 'Actual Sample2 callback and kill sweep ordering differs.'
    }
    foreach($bad in @(@('--ticks','0'),@('--ticks','1025'),@('--ticks','-1'),@('--ticks','1x'),@('--ticks','99999999999999999999'),@('--ticks','1','--ticks','2'),@('--slot','2048'),@('--factory','other'),@('--unknown','x'),@('--report','""'),@('--ticks'))){
        [IO.File]::WriteAllText($report,'preserve existing report')
        Check ((InvokeInspect ($base+$bad)) -ne 0) 'Malformed or duplicate SET CLI option was accepted.'
        Check ([IO.File]::ReadAllText($report) -ceq 'preserve existing report') 'Rejected SET CLI option changed an existing report.'
    }
    Check ((InvokeInspect @('--input',(Quote $inputFile),'--slot','499','--factory','sample2')) -ne 0) 'Missing report accepted.'
    Check ((InvokeInspect @('--input',(Quote $inputFile),'--slot','0','--factory','sample2','--report',(Quote $report))) -ne 0) 'Ineligible opaque slot accepted.'
    $jsonInput=Join-Path $scratch 'input.json'
    Copy-Item -LiteralPath $inputFile -Destination $jsonInput
    $jsonHash=(Get-FileHash -LiteralPath $jsonInput -Algorithm SHA256).Hash
    Check ((InvokeInspect @('--input',(Quote $jsonInput),'--slot','499','--factory','sample2','--report',(Quote $jsonInput))) -ne 0) 'Report/input alias accepted.'
    Check ((Get-FileHash -LiteralPath $jsonInput -Algorithm SHA256).Hash -ceq $jsonHash) 'Alias rejection changed input bytes.'
    $linked=Join-Path $scratch 'linked.json'
    New-Item -ItemType HardLink -Path $linked -Target $inputFile | Out-Null
    Check ((InvokeInspect @('--input',(Quote $inputFile),'--slot','499','--factory','sample2','--report',(Quote $linked))) -ne 0) 'Hard-link input/report alias accepted.'
    $directory=Join-Path $scratch 'directory.json'
    New-Item -ItemType Directory -Path $directory | Out-Null
    Check ((InvokeInspect @('--input',(Quote $inputFile),'--slot','499','--factory','sample2','--report',(Quote $directory))) -ne 0) 'Directory report accepted.'
    Check ((Get-FileHash -LiteralPath $inputFile -Algorithm SHA256).Hash -ceq $originalHash) 'SET input bytes changed during diagnostic runs.'
    Write-Output ('SET runtime CLI: '+$checks+' checks passed; real parser/Sample2/SET lifecycle/communication and protected output paths.')
}finally{
    if([IO.Path]::GetFullPath($scratch) -cne $scratchAbsolute -or -not $scratchAbsolute.StartsWith($tempAbsolute,[StringComparison]::OrdinalIgnoreCase)){throw 'Refusing unexpected cleanup target.'}
    Remove-Item -LiteralPath $scratchAbsolute -Recurse -Force
}
