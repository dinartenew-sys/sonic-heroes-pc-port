param([Parameter(Mandatory=$true)][string]$QueryTool, [Parameter(Mandatory=$true)][string]$Fixture)
$ErrorActionPreference = 'Stop'
$scratch = Join-Path ([IO.Path]::GetTempPath()) ('heroes-query-cli-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $scratch | Out-Null
$manifest = Join-Path $scratch 'manifest.json'
$report = Join-Path $scratch 'result.json'
$stdout = Join-Path $scratch 'stdout.txt'
$stderr = Join-Path $scratch 'stderr.txt'
$checks = 0
function WriteManifest([string]$Text) { [IO.File]::WriteAllText($manifest,$Text,(New-Object Text.UTF8Encoding($false))) }
function InvokeQuery([string]$ReportPath) {
    $arguments = @('--input',('"'+$Fixture+'"'),'--queries',('"'+$manifest+'"'),'--report',('"'+$ReportPath+'"'))
    $process = Start-Process -FilePath $QueryTool -ArgumentList $arguments -WindowStyle Hidden -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr
    if (-not $process.WaitForExit(15000)) { $process.Kill(); throw 'Batch query did not finish promptly.' }
    return $process.ExitCode
}
function Check([bool]$Condition,[string]$Message) { if(-not $Condition){throw $Message}; $script:checks++ }
try {
    $sourceHash=(Get-FileHash -LiteralPath $Fixture -Algorithm SHA256).Hash
    WriteManifest @'
heroes_collision_queries 1
segment "floor" 1 1 0 0 -4 0
segment "side" 0 0 0 6 0 0
segment "rear" 0 0 0 0 0 5
segment "miss" 20 1 0 0 -4 0
'@
    $exit=InvokeQuery $report
    Check ($exit -eq 0) ('Authored batch failed: '+[IO.File]::ReadAllText($stderr))
    $result=Get-Content -LiteralPath $report -Raw|ConvertFrom-Json
    Check ($result.passed -and $result.query_count -eq 4 -and $result.results.Count -eq 4) 'Authored batch count/pass contract failed.'
    $expected=@(@{Id='floor';Polygon=0;Fraction=0.625;Attribute=2},@{Id='side';Polygon=5;Fraction=0.75;Attribute=32768},@{Id='rear';Polygon=2;Fraction=0.65;Attribute=2147483649})
    for($index=0;$index -lt $expected.Count;$index++) {
        $row=$result.results[$index];$want=$expected[$index]
        Check ($row.id -ceq $want.Id -and $row.ok -and $row.hit -and $row.source_bits -eq 1 -and $row.tested_polygons -eq 6) 'Hit identity/source contract failed.'
        Check ($row.polygon_index -eq $want.Polygon -and $row.raw_attribute -eq $want.Attribute) 'Hit raw polygon metadata failed.'
        Check ([Math]::Abs($row.fraction-$want.Fraction) -lt 0.00001) 'Authored fraction failed.'
    }
    $miss=$result.results[3]
    Check ($miss.ok -and -not $miss.hit -and $miss.source_bits -eq 128 -and $miss.tested_polygons -eq 6) 'Valid miss failed.'
    Check ($null -eq $miss.polygon_index -and $null -eq $miss.contact -and $null -eq $miss.fraction -and $null -eq $miss.raw_attribute) 'Miss exposes invalid hit fields.'
    $badCases=@('heroes_collision_queries 2','heroes_collision_queries 1',("heroes_collision_queries 1`n"+'segment "same" 0 1 0 0 -3 0'+"`n"+'segment "same" 0 1 0 0 -3 0'),("heroes_collision_queries 1`n"+'segment "bad" 0 1 0 0 -3'),("heroes_collision_queries 1`n"+'segment "bad" 0 1 0 nan -3 0'),"heroes_collision_queries 1`nsegment unquoted 0 1 0 0 -3 0")
    foreach($bad in $badCases) { WriteManifest ($bad+"`n"); Check ((InvokeQuery $report) -ne 0) 'Malformed batch succeeded.' }
    $many=@('heroes_collision_queries 1')
    for($index=0;$index -lt 257;$index++){$many+='segment "q'+$index+'" 0 1 0 0 -3 0'}
    WriteManifest (($many -join "`n")+"`n"); Check ((InvokeQuery $report) -ne 0) 'Query-count limit failed.'
    [IO.File]::WriteAllBytes($manifest,[byte[]]@(0xc0,0xaf))
    Check ((InvokeQuery $report) -ne 0) 'Malformed UTF8 succeeded.'
    WriteManifest ("heroes_collision_queries 1`n"+'segment "safe" 1 1 0 0 -4 0'+"`n")
    $manifestHash=(Get-FileHash -LiteralPath $manifest -Algorithm SHA256).Hash
    Check ((InvokeQuery (Join-Path $scratch 'MANIFEST.JSON')) -ne 0) 'Case-only manifest/report alias succeeded.'
    Check ((Get-FileHash -LiteralPath $manifest -Algorithm SHA256).Hash -eq $manifestHash) 'Rejected report modified manifest.'
    Check ((Get-FileHash -LiteralPath $Fixture -Algorithm SHA256).Hash -eq $sourceHash) 'Batch modified its collision input.'
    Write-Output ('Collision batch CLI: '+$checks+' authored checks passed.')
} finally {
    foreach($path in @($manifest,$report,$stdout,$stderr)){if(Test-Path -LiteralPath $path){Remove-Item -LiteralPath $path -Force}}
    Remove-Item -LiteralPath $scratch
}
