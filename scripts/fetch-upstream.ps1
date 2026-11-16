param([string]$Destination)
$ErrorActionPreference = 'Stop'
$portRoot = Split-Path -Parent $PSScriptRoot
$lock = Get-Content -LiteralPath (Join-Path $portRoot 'upstream.lock.json') -Raw | ConvertFrom-Json
if (-not $Destination) { $Destination = Join-Path $portRoot 'upstream' }
$newClone = $false
if (Test-Path -LiteralPath $Destination) {
    $remote = & git -C $Destination remote get-url origin
    if ($LASTEXITCODE -ne 0 -or $remote -ne $lock.repository) { throw 'Existing destination is not the expected reference repository.' }
    $dirty = & git -C $Destination status --porcelain
    if ($LASTEXITCODE -ne 0 -or $dirty) { throw 'Reference checkout has local changes; preserve them first.' }
} else {
    & git clone --filter=blob:none --no-checkout $lock.repository $Destination
    if ($LASTEXITCODE -ne 0) { throw 'Reference clone failed.' }
    $newClone = $true
}
$currentCommit = & git -C $Destination rev-parse HEAD
if ($newClone -or $LASTEXITCODE -ne 0 -or $currentCommit -ne $lock.commit) {
    & git -C $Destination fetch origin $lock.commit
    if ($LASTEXITCODE -ne 0) { throw 'Pinned reference fetch failed.' }
    & git -C $Destination checkout --detach $lock.commit
    if ($LASTEXITCODE -ne 0) { throw 'Pinned reference checkout failed.' }
}
foreach ($entry in $lock.files.PSObject.Properties) {
    $text = [IO.File]::ReadAllText((Join-Path $Destination $entry.Name)).Replace("`r`n", "`n")
    $bytes = [Text.Encoding]::UTF8.GetBytes($text)
    $sha = [Security.Cryptography.SHA256]::Create()
    try { $actual = ([BitConverter]::ToString($sha.ComputeHash($bytes))).Replace('-', '').ToLowerInvariant() }
    finally { $sha.Dispose() }
    if ($actual -ne $entry.Value) { throw ('Reference source hash mismatch: ' + $entry.Name) }
}
Write-Output ('Verified upstream ' + $lock.commit)
