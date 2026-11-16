param([Parameter(Mandatory = $true)][string]$ImagePath)
$ErrorActionPreference = 'Stop'
$portRoot = Split-Path -Parent $PSScriptRoot
$expectedDiscHash = (Get-Content -LiteralPath (Join-Path $portRoot 'upstream.lock.json') -Raw | ConvertFrom-Json).disc_sha1
$sourcePath = (Resolve-Path -LiteralPath $ImagePath -ErrorAction Stop).Path
$headerStream = [IO.File]::OpenRead($sourcePath)
try {
    $headerBytes = New-Object byte[] 0x60
    if ($headerStream.Read($headerBytes, 0, $headerBytes.Length) -ne $headerBytes.Length) { throw 'Incomplete RVZ header.' }
    if ([BitConverter]::ToString($headerBytes, 0, 4) -ne '52-56-5A-01') { throw 'This importer requires an RVZ image.' }
    if ([Text.Encoding]::ASCII.GetString($headerBytes, 0x58, 6) -ne 'G9SE8P' -or
        $headerBytes[0x5E] -ne 0 -or $headerBytes[0x5F] -ne 0) { throw 'Reference must be G9SE8P, disc 1, revision 0.' }
} finally { $headerStream.Dispose() }

$referenceRoot = Join-Path $portRoot 'orig\G9SE8P'
New-Item -ItemType Directory -Force -Path $referenceRoot | Out-Null
$referenceImage = Join-Path $referenceRoot 'reference.rvz'
$sourceHash = (Get-FileHash -LiteralPath $sourcePath -Algorithm SHA256).Hash
if (Test-Path -LiteralPath $referenceImage) {
    if ((Get-FileHash -LiteralPath $referenceImage -Algorithm SHA256).Hash -ne $sourceHash) {
        throw 'A different private reference image already exists; preserve it before importing another.'
    }
} else {
    Copy-Item -LiteralPath $sourcePath -Destination $referenceImage
    if ((Get-FileHash -LiteralPath $referenceImage -Algorithm SHA256).Hash -ne $sourceHash) { throw 'Reference copy checksum mismatch.' }
}
$toolPath = & (Join-Path $PSScriptRoot 'get-reference-tool.ps1')
$buildDirectory = Join-Path $portRoot 'build'
New-Item -ItemType Directory -Force -Path $buildDirectory | Out-Null
& $toolPath disc verify $referenceImage *> (Join-Path $buildDirectory 'disc-verification.log')
if ($LASTEXITCODE -ne 0) { throw 'Whole-disc verification failed; see build/disc-verification.log.' }
& (Join-Path $PSScriptRoot 'verify-disc-log.ps1') -LogPath (Join-Path $buildDirectory 'disc-verification.log')
$discRoot = Join-Path $referenceRoot 'disc'
$completionPath = Join-Path $referenceRoot 'extraction-complete.json'
if (Test-Path -LiteralPath $discRoot) {
    if (-not (Test-Path -LiteralPath $completionPath)) { throw 'An unmarked or partial extraction already exists; preserve it before importing again.' }
    $completion = Get-Content -LiteralPath $completionPath -Raw | ConvertFrom-Json
    if ($completion.schema_version -ne 1 -or $completion.image_sha256 -ne $sourceHash -or
        $completion.disc_sha1 -ne $expectedDiscHash) {
        throw 'Extraction marker does not identify the verified reference image.'
    }
    $currentFileCount = @(Get-ChildItem -LiteralPath $discRoot -File -Recurse).Count
    if ($currentFileCount -ne $completion.file_count) { throw 'Extracted file count differs from the completed extraction.' }
} else {
    & $toolPath disc extract $referenceImage $discRoot *> (Join-Path $buildDirectory 'reference-extract.log')
    if ($LASTEXITCODE -ne 0) { throw 'Extraction failed; preserve the partial disc directory before retrying.' }
    $completion = [ordered]@{
        schema_version = 1
        image_sha256 = $sourceHash
        disc_sha1 = $expectedDiscHash
        file_count = @(Get-ChildItem -LiteralPath $discRoot -File -Recurse).Count
    }
    [IO.File]::WriteAllText($completionPath,($completion | ConvertTo-Json) + [Environment]::NewLine,(New-Object Text.UTF8Encoding($false)))
}
& (Join-Path $PSScriptRoot 'verify-reference.ps1') -DiscRoot $discRoot
if (-not $?) { throw 'Reference input validation failed.' }
Write-Output 'Private reference image and extracted inputs verified. No source rebuild was performed.'
