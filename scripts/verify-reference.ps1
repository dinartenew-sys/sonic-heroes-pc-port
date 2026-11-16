param(
    [string]$DiscRoot,
    [string]$ReportPath
)

$ErrorActionPreference = 'Stop'
$portRoot = Split-Path -Parent $PSScriptRoot
if (-not $DiscRoot) { $DiscRoot = Join-Path $portRoot 'orig\G9SE8P\disc' }
if (-not $ReportPath) { $ReportPath = Join-Path $portRoot 'build\reference-validation.json' }
$discDirectory = [IO.Path]::GetFullPath($DiscRoot)
$reportFile = [IO.Path]::GetFullPath($ReportPath)
$portPrefix = [IO.Path]::GetFullPath($portRoot).TrimEnd('\', '/') + [IO.Path]::DirectorySeparatorChar
$discPrefix = $discDirectory.TrimEnd('\', '/') + [IO.Path]::DirectorySeparatorChar
$allowedReportDirectory = $false
foreach ($outputDirectory in @('build', 'out', 'local\reports')) {
    $outputPrefix = (Join-Path $portPrefix $outputDirectory).TrimEnd('\', '/') + [IO.Path]::DirectorySeparatorChar
    if ($reportFile.StartsWith($outputPrefix, [StringComparison]::OrdinalIgnoreCase)) {
        $allowedReportDirectory = $true
    }
}
if (-not $reportFile.StartsWith($portPrefix, [StringComparison]::OrdinalIgnoreCase) -or
    -not $allowedReportDirectory -or
    $reportFile.StartsWith($discPrefix, [StringComparison]::OrdinalIgnoreCase)) {
    throw 'Report must be inside ignored build, out or local/reports, outside the input disc directory.'
}
if ([IO.Path]::GetExtension($reportFile) -ne '.json') { throw 'Report must have a .json extension.' }
$reportAncestor = $reportFile
while ($reportAncestor -and -not $reportAncestor.Equals($portRoot, [StringComparison]::OrdinalIgnoreCase)) {
    if (Test-Path -LiteralPath $reportAncestor) {
        $existingItem = Get-Item -LiteralPath $reportAncestor -Force
        if (($existingItem.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0 -or $existingItem.LinkType -eq 'HardLink') {
            throw 'Report paths must not pass through filesystem links.'
        }
    }
    $reportAncestor = Split-Path -Parent $reportAncestor
}
& git -C $portRoot check-ignore --quiet --no-index -- $reportFile
if ($LASTEXITCODE -ne 0) { throw 'Report path is not ignored by the port repository.' }

$report = [ordered]@{
    schema_version = 1
    check = 'Original GameCube reference inputs; no source rebuild or runtime comparison'
    reference_commit = $null
    target = 'G9SE8P North America revision 0'
    passed = $false
    configured_artifact_count = 18
    matched_artifact_count = 0
    header = $null
    artifacts = @()
    errors = @()
}
$validationError = $null
try {
    $lock = Get-Content -LiteralPath (Join-Path $portRoot 'upstream.lock.json') -Raw | ConvertFrom-Json
    if ($lock.commit -notmatch '^[0-9a-f]{40}$' -or $lock.target -ne $report.target) {
        throw 'Reference lock has an unsupported commit or target.'
    }
    $report.reference_commit = $lock.commit
    $referenceRoot = Join-Path $portRoot 'upstream'
    $actualCommit = & git -C $referenceRoot rev-parse HEAD 2>$null
    if ($LASTEXITCODE -ne 0 -or $actualCommit -ne $lock.commit) {
        throw 'Reference checkout is absent or differs from the locked commit.'
    }
    $dirtyReference = & git -C $referenceRoot status --porcelain 2>$null
    if ($LASTEXITCODE -ne 0 -or $dirtyReference) {
        throw 'Reference checkout is not clean.'
    }

    # Only accept the fixed manifest layout; never use its text as arbitrary paths.
    $manifestPath = Join-Path $referenceRoot 'config\G9SE8P\build.sha1'
    $expectedInputs = @()
    $seenNames = @{}
    foreach ($line in (Get-Content -LiteralPath $manifestPath)) {
        if ($line -notmatch '^([0-9a-f]{40})  build/G9SE8P/(main\.dol|([A-Za-z0-9_]+)/\3\.rel)$') {
            throw 'The pinned artifact manifest has an unexpected entry.'
        }
        $expectedHash = $Matches[1]
        $inputName = if ($Matches[2] -eq 'main.dol') { 'sys/main.dol' } else { 'files/' + $Matches[3] + '.rel' }
        if ($seenNames.ContainsKey($inputName)) { throw 'The pinned artifact manifest has a duplicate entry.' }
        $seenNames[$inputName] = $true
        $expectedInputs += [PSCustomObject]@{ path = $inputName; expected_sha1 = $expectedHash }
    }
    if ($expectedInputs.Count -ne 18 -or -not $seenNames.ContainsKey('sys/main.dol')) {
        throw 'The pinned manifest must contain main.dol and seventeen REL modules.'
    }

    $bootPath = Join-Path $discDirectory 'sys\boot.bin'
    if (-not (Test-Path -LiteralPath $bootPath -PathType Leaf)) {
        $report.errors += 'Missing sys/boot.bin.'
    } else {
        $discHeader = New-Object byte[] 0x20
        $bootStream = [IO.File]::OpenRead($bootPath)
        try { $readCount = $bootStream.Read($discHeader, 0, $discHeader.Length) }
        finally { $bootStream.Dispose() }
        if ($readCount -ne $discHeader.Length) {
            $report.errors += 'Incomplete sys/boot.bin header.'
        } else {
            $gameId = [Text.Encoding]::ASCII.GetString($discHeader, 0, 6)
            $headerMatches = $gameId -eq 'G9SE8P' -and $discHeader[6] -eq 0 -and $discHeader[7] -eq 0 -and
                [BitConverter]::ToString($discHeader, 0x1C, 4) -eq 'C2-33-9F-3D'
            $report.header = [ordered]@{
                path = 'sys/boot.bin'
                game_id = $gameId
                disc_number = [int]$discHeader[6]
                revision = [int]$discHeader[7]
                gamecube_magic = [BitConverter]::ToString($discHeader, 0x1C, 4)
                passed = [bool]$headerMatches
            }
            if (-not $headerMatches) { $report.errors += 'Disc header does not identify the required GameCube release.' }
        }
    }

    foreach ($inputEntry in $expectedInputs) {
        $inputPath = Join-Path $discDirectory $inputEntry.path
        $actualHash = $null
        $result = 'missing'
        if (Test-Path -LiteralPath $inputPath -PathType Leaf) {
            $actualHash = (Get-FileHash -LiteralPath $inputPath -Algorithm SHA1).Hash.ToLowerInvariant()
            $result = if ($actualHash -eq $inputEntry.expected_sha1) { 'match' } else { 'mismatch' }
        }
        $report.artifacts += [ordered]@{
            path = $inputEntry.path
            expected_sha1 = $inputEntry.expected_sha1
            actual_sha1 = $actualHash
            result = $result
        }
        if ($result -eq 'match') {
            $report.matched_artifact_count++
        } else {
            $report.errors += $inputEntry.path + ': ' + $result + '.'
        }
    }
    $report.passed = $report.errors.Count -eq 0 -and $report.matched_artifact_count -eq 18
} catch {
    $validationError = $_
    # Exception messages may contain personal absolute paths; keep them out of JSON.
    $report.errors += 'Validation could not complete. Inspect the local command error for details.'
}

$reportDirectory = Split-Path -Parent $reportFile
[IO.Directory]::CreateDirectory($reportDirectory) | Out-Null
$json = $report | ConvertTo-Json -Depth 8
[IO.File]::WriteAllText($reportFile, $json + [Environment]::NewLine, (New-Object Text.UTF8Encoding($false)))
if ($validationError) { throw $validationError }
if (-not $report.passed) {
    throw ('Reference input validation failed: {0}/18 hashes match; see the ignored JSON report.' -f $report.matched_artifact_count)
}
Write-Output ('Reference inputs verified: header and 18/18 hashes at upstream ' + $report.reference_commit)
