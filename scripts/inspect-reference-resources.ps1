param(
    [string]$DiscRoot,
    [ValidateSet('Debug', 'Release')][string]$Configuration = 'Release'
)
$ErrorActionPreference = 'Stop'
$portRoot = Split-Path -Parent $PSScriptRoot
if (-not $DiscRoot) { $DiscRoot = Join-Path $portRoot 'orig\G9SE8P\disc' }
$discDirectory = [IO.Path]::GetFullPath($DiscRoot)
$inputDirectory = Join-Path $discDirectory 'files'
$inspector = Join-Path $portRoot ('build\win32\' + $Configuration + '\HeroesResourceInspect.exe')
if (-not (Test-Path -LiteralPath $inspector -PathType Leaf)) { throw 'Build the Windows resource inspector first.' }
& (Join-Path $PSScriptRoot 'verify-reference.ps1') -DiscRoot $discDirectory
$resources = @(Get-ChildItem -LiteralPath $inputDirectory -File -Recurse | Where-Object { $_.Extension -in @('.txd', '.dff') } | Sort-Object FullName)
if ($resources.Count -eq 0) { throw 'No standalone RenderWare texture/model resources were found.' }
$results = @()
foreach ($resource in $resources) {
    $metadataText = & $inspector --input $resource.FullName
    $inspectionExit = $LASTEXITCODE
    $metadata = ($metadataText -join [Environment]::NewLine) | ConvertFrom-Json
    $relativePath = $resource.FullName.Substring($discDirectory.TrimEnd('\', '/').Length + 1).Replace('\', '/')
    $results += [ordered]@{
        path = $relativePath
        passed = $inspectionExit -eq 0 -and $metadata.passed
        bytes = $metadata.input_bytes
        sha256 = (Get-FileHash -LiteralPath $resource.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
        chunks = $metadata.chunks
        error = $metadata.error
    }
}
$failures = @($results | Where-Object { -not $_.passed })
$report = [ordered]@{
    schema_version = 1
    check = 'Top-level standalone RenderWare headers through reconstructed source; no payload decoding'
    reference_commit = (Get-Content -LiteralPath (Join-Path $portRoot 'upstream.lock.json') -Raw | ConvertFrom-Json).commit
    passed = $failures.Count -eq 0
    resource_count = $results.Count
    passed_count = $results.Count - $failures.Count
    resources = $results
}
$reportPath = Join-Path $portRoot 'build\resource-validation.json'
$reportJson = $report | ConvertTo-Json -Depth 9
[IO.File]::WriteAllText($reportPath,$reportJson + [Environment]::NewLine,(New-Object Text.UTF8Encoding($false)))
if ($failures.Count -ne 0) { throw ('Resource inspection failed for {0}/{1} files; see build/resource-validation.json.' -f $failures.Count,$results.Count) }
Write-Output ('Standalone resource headers inspected: {0}/{0}. Texture/model payloads were not decoded.' -f $results.Count)
