param([Parameter(Mandatory = $true)][string]$LogPath)
$ErrorActionPreference = 'Stop'
$portRoot = Split-Path -Parent $PSScriptRoot
$sourceLock = Get-Content -LiteralPath (Join-Path $portRoot 'upstream.lock.json') -Raw | ConvertFrom-Json
if ($sourceLock.disc_sha1 -notmatch '^[0-9a-f]{40}$') { throw 'Expected decompressed disc SHA-1 is absent from the reference lock.' }
$logText = Get-Content -LiteralPath $LogPath -Raw
$digestLines = [regex]::Matches($logText, '(?im)^SHA-1\s*:\s*([0-9a-f]{40})(?:\s|$)')
if ($digestLines.Count -ne 1 -or $digestLines[0].Groups[1].Value.ToLowerInvariant() -ne $sourceLock.disc_sha1) {
    throw 'Whole-disc SHA-1 does not match the locked North American reference.'
}
Write-Output ('Decompressed reference disc SHA-1 verified: ' + $sourceLock.disc_sha1)
