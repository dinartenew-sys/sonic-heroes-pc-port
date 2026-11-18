param()
$ErrorActionPreference = 'Stop'
$portRoot = Split-Path -Parent $PSScriptRoot
& (Join-Path $PSScriptRoot 'verify-reference.ps1')
$archiveTool = Join-Path $portRoot 'build\win32\Release\HeroesArchive.exe'
if (-not (Test-Path -LiteralPath $archiveTool)) { throw 'Build the archive tool first.' }
foreach ($relativeArchive in @('s01.one', 's01obj.one', 'playmodel\so_dff.one')) {
    $inputFile = Join-Path (Join-Path $portRoot 'orig\G9SE8P\disc\files') $relativeArchive
    $outputDirectory = Join-Path $portRoot ('build\archive-validation\' + [IO.Path]::GetFileNameWithoutExtension($inputFile))
    $entryDirectory = Join-Path $outputDirectory 'entries'
    New-Item -ItemType Directory -Force -Path $entryDirectory | Out-Null
    $indexReport = Join-Path $outputDirectory 'index.json'
    & $archiveTool --input $inputFile --report $indexReport | Out-Null
    if ($LASTEXITCODE -ne 0) { throw 'Actual archive index failed.' }
    $index = Get-Content -LiteralPath $indexReport -Raw | ConvertFrom-Json
    if (-not $index.passed -or $index.entry_count -eq 0) { throw 'Archive has no validated entries.' }
    $seenNames = @{}
    foreach ($entry in $index.entries) {
        if ($entry.name -notmatch '^[A-Za-z0-9_.-]{1,63}$' -or [IO.Path]::GetFileName($entry.name) -ne $entry.name -or $seenNames.ContainsKey($entry.name)) {
            throw 'Entry names are not unique safe output filenames; preserve the archive for manual investigation.'
        }
        $seenNames[$entry.name] = $true
        $entryPath = Join-Path $entryDirectory $entry.name
        & $archiveTool --input $inputFile --entry $entry.id --output $entryPath | Out-Null
        if ($LASTEXITCODE -ne 0) { throw ('Actual archive entry expansion failed: ID ' + $entry.id) }
    }
    $oracleReport = Join-Path $outputDirectory 'independent-oracle.json'
    & (Join-Path $PSScriptRoot 'invoke-python.ps1') -ScriptPath (Join-Path $portRoot 'tests\reference_archive_oracle.py') -ScriptArguments @('--input',$inputFile,'--port-directory',$entryDirectory,'--report',$oracleReport)
    if ($LASTEXITCODE -ne 0) { throw 'Independent archive comparison failed.' }
    $oracle = Get-Content -LiteralPath $oracleReport -Raw | ConvertFrom-Json
    if (-not $oracle.passed -or $oracle.entry_count -ne $index.entry_count) { throw 'Independent archive report is incomplete or contains differences.' }
    Write-Output ('Archive verified: {0}, {1} entries.' -f [IO.Path]::GetFileName($inputFile),$index.entry_count)
}
