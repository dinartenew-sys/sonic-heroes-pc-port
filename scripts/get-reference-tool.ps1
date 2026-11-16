param()
$ErrorActionPreference = 'Stop'
$portRoot = Split-Path -Parent $PSScriptRoot
$toolLock = (Get-Content -LiteralPath (Join-Path $portRoot 'tools.lock.json') -Raw | ConvertFrom-Json).dtk
$toolDirectory = Join-Path $portRoot 'local\tools'
$toolPath = Join-Path $toolDirectory ('dtk-v' + $toolLock.version + '.exe')
New-Item -ItemType Directory -Force -Path $toolDirectory | Out-Null
if (-not (Test-Path -LiteralPath $toolPath)) {
    $downloadPath = $toolPath + '.download'
    Invoke-WebRequest -Uri $toolLock.url -OutFile $downloadPath -UseBasicParsing
    $downloadHash = (Get-FileHash -LiteralPath $downloadPath -Algorithm SHA256).Hash.ToLowerInvariant()
    if ($downloadHash -ne $toolLock.sha256) { throw 'Public reference tool checksum mismatch; refusing to use download.' }
    Move-Item -LiteralPath $downloadPath -Destination $toolPath
}
$actualHash = (Get-FileHash -LiteralPath $toolPath -Algorithm SHA256).Hash.ToLowerInvariant()
if ($actualHash -ne $toolLock.sha256) { throw 'Local reference tool checksum mismatch; refusing to execute it.' }
Write-Output $toolPath
