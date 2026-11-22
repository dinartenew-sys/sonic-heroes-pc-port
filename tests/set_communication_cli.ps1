param([Parameter(Mandatory=$true)][string]$QueryTool)
$ErrorActionPreference='Stop'
$scratch=Join-Path ([IO.Path]::GetTempPath()) ('heroes-set-communication-'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $scratch|Out-Null
$inputPath=Join-Path $scratch 'input.json'
$manifest=Join-Path $scratch 'manifest.json'
$report=Join-Path $scratch 'report.json'
$stdout=Join-Path $scratch 'stdout.txt'
$stderr=Join-Path $scratch 'stderr.txt'
$alias=Join-Path $scratch 'input-alias.json'
$checks=0
function Check([bool]$Condition,[string]$Message){if(-not $Condition){throw $Message};$script:checks++}
function Quote([string]$Value){return '"'+$Value+'"'}
function Word([byte[]]$Bytes,[int]$Offset,[uint32]$Value){for($part=0;$part -lt 4;$part++){$Bytes[$Offset+$part]=[byte](($Value -shr ((3-$part)*8)) -band 255)}}
function Slot([byte[]]$Bytes,[int]$Index,[uint32]$Flags,[byte]$Id,[byte]$Type){$offset=$Index*48;Word $Bytes ($offset+24) $Flags;$Bytes[$offset+42]=$Id;$Bytes[$offset+41]=$Type}
function WriteManifest([string]$Text){[IO.File]::WriteAllText($manifest,$Text,(New-Object Text.UTF8Encoding($false)))}
function InvokeQuery([string]$ReportPath,[string[]]$Mode=@('--mode','serialized-condition-replay')){
    $arguments=@('--input',(Quote $inputPath),'--queries',(Quote $manifest),'--report',(Quote $ReportPath))+$Mode
    $process=Start-Process -FilePath $QueryTool -ArgumentList $arguments -WindowStyle Hidden -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr
    if(-not $process.WaitForExit(15000)){$process.Kill();throw 'Bounded SET communication replay did not finish promptly.'}
    return $process.ExitCode
}
try{
    # All bytes are authored. Zero list/type records deliberately participate
    # when their explicit replay condition bit is set; no object is spawned.
    [byte[]]$bytes=New-Object byte[] 0x18000
    Slot $bytes 0 1 7 0; Word $bytes 0 2143289344;Word $bytes 44 4294967295
    Slot $bytes 499 2147483649 7 3
    Slot $bytes 2047 1 7 2
    Slot $bytes 100 2 7 1
    Slot $bytes 5 16777216 255 0
    Slot $bytes 42 1 255 0
    Slot $bytes 777 1 0 1
    Slot $bytes 17 4 128 1
    [IO.File]::WriteAllBytes($inputPath,$bytes)
    $inputHash=(Get-FileHash -LiteralPath $inputPath -Algorithm SHA256).Hash
    WriteManifest "heroes_set_communication_queries 1`nid 0`nid 7`nid 128`nid 255`n"
    Check ((InvokeQuery $report) -eq 0) ('Authored SET communication batch failed: '+[IO.File]::ReadAllText($stderr))
    $result=Get-Content -LiteralPath $report -Raw|ConvertFrom-Json
    Check ($result.format -ceq 'sonic-heroes-set-communication-v1' -and $result.passed -and $result.mode -ceq 'serialized-condition-replay' -and $result.query_count -eq 4 -and $result.results.Count -eq 4) 'SET communication report format/mode/count differs.'
    Check ($result.slot_count -eq 2048 -and $result.input_bytes -eq 98304 -and $result.serialized_present_count -eq 5 -and $result.eligible_slot_count -eq 5 -and $result.eligible_zero_object_id_slot_count -eq 2 -and $result.no_slot -eq 65535) 'SET replay omitted raw slots, used list/type activation, or decoded condition bytes incorrectly.'
    $zero=$result.results[0];$chain=$result.results[1];$empty=$result.results[2];$lastId=$result.results[3]
    Check ($zero.communication_id -eq 0 -and $zero.ok -and $zero.head -eq 777 -and $zero.tail -eq 777 -and $zero.entries.Count -eq 1 -and $zero.entries[0].previous -eq 65535 -and $zero.entries[0].next -eq 65535) 'ID-zero singleton endpoint contract differs.'
    Check ($chain.communication_id -eq 7 -and $chain.ok -and $chain.head -eq 0 -and $chain.tail -eq 2047 -and ($chain.entries.slot -join ',') -ceq '0,499,2047') 'Sparse ordered chain lost slot zero, slot2047 or zero-list/type records.'
    Check (($chain.entries.previous -join ',') -ceq '65535,0,499' -and ($chain.entries.next -join ',') -ceq '499,2047,65535') 'Bidirectional chain links differ.'
    Check ($empty.communication_id -eq 128 -and $empty.ok -and $empty.head -eq 65535 -and $empty.tail -eq 65535 -and $empty.entries.Count -eq 0) 'Nonzero flags without bit zero incorrectly activated a record.'
    Check ($lastId.communication_id -eq 255 -and $lastId.ok -and $lastId.head -eq 42 -and $lastId.tail -eq 42 -and $lastId.entries.Count -eq 1) 'ID255 or big-endian flag decoding differs.'
    $all=@('heroes_set_communication_queries 1')
    for($id=0;$id -lt 256;$id++){$all+='id '+$id}
    WriteManifest (($all -join "`n")+"`n")
    Check ((InvokeQuery $report) -eq 0) 'Complete bounded256-ID replay failed.'
    $allResult=Get-Content -LiteralPath $report -Raw|ConvertFrom-Json
    Check ($allResult.query_count -eq 256 -and $allResult.results.Count -eq 256 -and @($allResult.results|Where-Object{-not $_.ok}).Count -eq 0) 'Complete ID-byte domain omitted results or failed.'
    Check (($allResult.results|ForEach-Object{$_.entries.Count}|Measure-Object -Sum).Sum -eq 5) 'Complete ID partition omitted or duplicated eligible slots.'
    [byte[]]$withBom=([byte[]]@(0xef,0xbb,0xbf))+[Text.Encoding]::UTF8.GetBytes("# authored comment`nheroes_set_communication_queries 1`n`nid 7 # comment`n")
    [IO.File]::WriteAllBytes($manifest,$withBom)
    Check ((InvokeQuery $report) -eq 0) 'UTF8 BOM, comments or empty manifest lines were rejected.'
    $bad=@('heroes_set_communication_queries 2','heroes_set_communication_queries 1',"heroes_set_communication_queries 1`nid -1","heroes_set_communication_queries 1`nid 256","heroes_set_communication_queries 1`nid 7`nid 7","heroes_set_communication_queries 1`nid 0 1","heroes_set_communication_queries 1`nid quoted","heroes_set_communication_queries 1`npoint 0","heroes_set_communication_queries 1`nid 9999999999999999999")
    foreach($text in $bad){WriteManifest ($text+"`n");Check ((InvokeQuery $report) -eq 2) 'Malformed/out-of-range/duplicate communication manifest succeeded.'}
    WriteManifest (($all -join "`n")+"`nid 0`n");Check ((InvokeQuery $report) -eq 2) 'Manifest beyond the unique byte-domain query budget succeeded.'
    [IO.File]::WriteAllBytes($manifest,[byte[]]@(0xc0,0xaf));Check ((InvokeQuery $report) -eq 2) 'Malformed UTF8 communication manifest succeeded.'
    [IO.File]::WriteAllBytes($manifest,(New-Object byte[] 1048577));Check ((InvokeQuery $report) -eq 2) 'Manifest byte budget was not enforced.'
    WriteManifest "heroes_set_communication_queries 1`nid 7`n"
    Check ((InvokeQuery -ReportPath $report -Mode @()) -eq 2) 'Replay ran without explicit interpretation mode.'
    Check ((InvokeQuery -ReportPath $report -Mode @('--mode','original-activation')) -eq 2) 'Unsupported activation mode was accepted.'
    Check ((InvokeQuery -ReportPath $report -Mode @('--mode','serialized-condition-replay','--mode','serialized-condition-replay')) -eq 2) 'Duplicate explicit replay mode was accepted.'
    $manifestHash=(Get-FileHash -LiteralPath $manifest -Algorithm SHA256).Hash
    Check ((InvokeQuery (Join-Path $scratch 'MANIFEST.JSON')) -eq 2) 'Case-only manifest/report alias succeeded.'
    Check ((Get-FileHash -LiteralPath $manifest -Algorithm SHA256).Hash -eq $manifestHash) 'Rejected report changed its manifest.'
    New-Item -ItemType HardLink -Path $alias -Target $inputPath|Out-Null
    Check ((InvokeQuery $alias) -eq 2) 'Hardlinked input/report alias succeeded.'
    Check ((InvokeQuery (Join-Path $scratch 'INPUT.JSON')) -eq 2) 'Case-only input/report alias succeeded.'
    Check ((Get-FileHash -LiteralPath $inputPath -Algorithm SHA256).Hash -eq $inputHash) 'SET replay or rejected report changed source bytes.'
    [IO.File]::WriteAllBytes($inputPath,[byte[]]@(1,2,3))
    Check ((InvokeQuery $report) -eq 1) 'Short SET input did not return a resource failure.'
    $failed=Get-Content -LiteralPath $report -Raw|ConvertFrom-Json
    Check (-not $failed.passed -and $failed.results.Count -eq 0 -and $failed.error.Length -gt 0) 'Malformed SET retained a stale/partial successful report.'
    Write-Output ('SET communication CLI: '+$checks+' authored checks passed.')
}finally{
    foreach($path in @($alias,$inputPath,$manifest,$report,$stdout,$stderr)){if(Test-Path -LiteralPath $path){Remove-Item -LiteralPath $path -Force}}
    Remove-Item -LiteralPath $scratch
}
