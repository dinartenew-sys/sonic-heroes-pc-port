param([Parameter(Mandatory=$true)][string]$QueryTool, [Parameter(Mandatory=$true)][string]$Fixture)
$ErrorActionPreference = 'Stop'
$scratch = Join-Path ([IO.Path]::GetTempPath()) ('heroes-tree-cli-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $scratch | Out-Null
$inputPath = Join-Path $scratch 'input.json'
$manifest = Join-Path $scratch 'manifest.json'
$report = Join-Path $scratch 'result.json'
$stdout = Join-Path $scratch 'stdout.txt'
$stderr = Join-Path $scratch 'stderr.txt'
$alias = Join-Path $scratch 'input-alias.json'
$checks = 0
function WriteManifest([string]$Text) { [IO.File]::WriteAllText($manifest,$Text,(New-Object Text.UTF8Encoding($false))) }
function InvokeQuery([string]$ReportPath) {
    $arguments = @('--input',('"'+$inputPath+'"'),'--queries',('"'+$manifest+'"'),'--report',('"'+$ReportPath+'"'))
    $process = Start-Process -FilePath $QueryTool -ArgumentList $arguments -WindowStyle Hidden -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr
    if (-not $process.WaitForExit(15000)) { $process.Kill(); throw 'Tree lookup batch did not finish promptly.' }
    return $process.ExitCode
}
function Check([bool]$Condition,[string]$Message) { if(-not $Condition){throw $Message}; $script:checks++ }
function U16([byte[]]$Bytes,[int]$Offset,[uint16]$Value) { $Bytes[$Offset]=[byte]($Value -shr 8); $Bytes[$Offset+1]=[byte]($Value -band 255) }
try {
    # Reuse only the authored collision fixture's serialization, with natural
    # four-quadrant grid coordinates. No original game file is read by this test.
    $sourceHash=(Get-FileHash -LiteralPath $Fixture -Algorithm SHA256).Hash
    [byte[]]$bytes=[IO.File]::ReadAllBytes($Fixture)
    $nodeOffset=([int]$bytes[4] -shl 24) -bor ([int]$bytes[5] -shl 16) -bor ([int]$bytes[6] -shl 8) -bor $bytes[7]
    for($index=0;$index -lt 5;$index++) {
        $gridX=if($index -eq 2 -or $index -eq 4){4}else{0}
        $gridZ=if($index -ge 3){4}else{0}
        U16 $bytes ($nodeOffset+$index*32+20) $gridX
        U16 $bytes ($nodeOffset+$index*32+22) $gridZ
    }
    [IO.File]::WriteAllBytes($inputPath,$bytes)
    $inputHash=(Get-FileHash -LiteralPath $inputPath -Algorithm SHA256).Hash
    WriteManifest @'
heroes_collision_tree_queries 1
point "southwest" 0 11 2
point "southeast-tie" 1.25 -12 2
point "northwest-tie" 0 13 3.75
point "northeast-ties" 1.25 -14 3.75
point "outside" -10000 15 10000
point "same-xz-new-y" 1.25 1000000 3.75
'@
    $exit=InvokeQuery $report
    Check ($exit -eq 0) ('Authored tree batch failed: '+[IO.File]::ReadAllText($stderr))
    $result=Get-Content -LiteralPath $report -Raw|ConvertFrom-Json
    Check ($result.format -ceq 'sonic-heroes-collision-tree-query-v1' -and $result.passed -and $result.query_count -eq 6 -and $result.results.Count -eq 6) 'Tree batch format/count/pass contract failed.'
    Check ($result.node_count -eq 5 -and $result.raw_root_length -eq 4 -and $result.effective_root_length -eq 4) 'Tree header metadata differs.'
    $expected=@(@{Node=1;X=0.25;Y=11;Z=2.75;Word=3405676544;Refs='0'},@{Node=2;X=2.25;Y=-12;Z=2.75;Word=2147647489;Refs='1,2'},@{Node=3;X=0.25;Y=13;Z=4.75;Word=44;Refs='0,2,2,4'},@{Node=4;X=2.25;Y=-14;Z=4.75;Word=4294967295;Refs=''},@{Node=3;X=0.25;Y=15;Z=4.75;Word=44;Refs='0,2,2,4'},@{Node=4;X=2.25;Y=1000000;Z=4.75;Word=4294967295;Refs=''})
    for($index=0;$index -lt $expected.Count;$index++) {
        $row=$result.results[$index];$want=$expected[$index]
        Check ($row.ok -and $row.error -ceq '' -and $row.node.number -eq $want.Node -and $row.node.first_child -eq 0 -and $row.node.depth -eq 1) 'Leaf identity/source metadata differs.'
        Check ($row.center[0] -eq $want.X -and $row.center[1] -eq $want.Y -and $row.center[2] -eq $want.Z) 'Leaf center or copied input Y differs.'
        Check ($row.node.raw_reference_word -eq $want.Word -and ($row.node.references -join ',') -ceq $want.Refs) 'Serialized reference word or decoded list differs.'
    }
    $badCases=@('heroes_collision_tree_queries 2','heroes_collision_tree_queries 1',("heroes_collision_tree_queries 1`n"+'point "same" 0 1 0'+"`n"+'point "same" 0 1 0'),("heroes_collision_tree_queries 1`n"+'point "bad" 0 1'),("heroes_collision_tree_queries 1`n"+'point "bad" nan 1 0'),"heroes_collision_tree_queries 1`npoint unquoted 0 1 0",("heroes_collision_tree_queries 1`n"+'point "bad" 0 1 0 2'))
    foreach($bad in $badCases) { WriteManifest ($bad+"`n"); Check ((InvokeQuery $report) -ne 0) 'Malformed tree batch succeeded.' }
    $many=@('heroes_collision_tree_queries 1')
    for($index=0;$index -lt 257;$index++){$many+='point "q'+$index+'" 0 1 0'}
    WriteManifest (($many -join "`n")+"`n"); Check ((InvokeQuery $report) -ne 0) 'Tree query-count limit failed.'
    [IO.File]::WriteAllBytes($manifest,[byte[]]@(0xc0,0xaf))
    Check ((InvokeQuery $report) -ne 0) 'Malformed UTF8 tree manifest succeeded.'
    WriteManifest ("heroes_collision_tree_queries 1`n"+'point "safe" 0 1 0'+"`n")
    $manifestHash=(Get-FileHash -LiteralPath $manifest -Algorithm SHA256).Hash
    Check ((InvokeQuery (Join-Path $scratch 'MANIFEST.JSON')) -ne 0) 'Case-only tree manifest/report alias succeeded.'
    Check ((Get-FileHash -LiteralPath $manifest -Algorithm SHA256).Hash -eq $manifestHash) 'Rejected tree report modified manifest.'
    New-Item -ItemType HardLink -Path $alias -Target $inputPath | Out-Null
    Check ((InvokeQuery $alias) -ne 0) 'Hard-linked tree input/report alias succeeded.'
    Check ((Get-FileHash -LiteralPath $inputPath -Algorithm SHA256).Hash -eq $inputHash) 'Tree batch modified its collision input.'
    # An invalid serialized resource produces a fresh failed report and nonzero
    # exit, never a partial passed batch or stale success record.
    [IO.File]::WriteAllBytes($inputPath,[byte[]]@(1,2,3))
    Check ((InvokeQuery $report) -eq 1) 'Malformed tree input did not return a resource failure.'
    $failed=Get-Content -LiteralPath $report -Raw|ConvertFrom-Json
    Check (-not $failed.passed -and $failed.results.Count -eq 0 -and $failed.error.Length -gt 0) 'Malformed resource exposed partial/stale success.'
    Check ((Get-FileHash -LiteralPath $Fixture -Algorithm SHA256).Hash -eq $sourceHash) 'Tree CLI test modified its authored source fixture.'
    Write-Output ('Collision tree batch CLI: '+$checks+' authored checks passed.')
} finally {
    foreach($path in @($alias,$inputPath,$manifest,$report,$stdout,$stderr)){if(Test-Path -LiteralPath $path){Remove-Item -LiteralPath $path -Force}}
    Remove-Item -LiteralPath $scratch
}
