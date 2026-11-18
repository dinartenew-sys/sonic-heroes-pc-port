param()
$ErrorActionPreference = 'Stop'
$portRoot = Split-Path -Parent $PSScriptRoot
$pythonLock = (Get-Content -LiteralPath (Join-Path $portRoot 'tools.lock.json') -Raw | ConvertFrom-Json).python
if (-not $pythonLock -or $pythonLock.version -notmatch '^3\.[0-9]+\.[0-9]+$' -or $pythonLock.sha256 -notmatch '^[0-9a-f]{64}$') {
    throw 'Project Python is not pinned in tools.lock.json.'
}
$toolRoot = Join-Path $portRoot 'local\tools'
New-Item -ItemType Directory -Force -Path $toolRoot | Out-Null
$package = Join-Path $toolRoot ('python-' + $pythonLock.version + '-embed-amd64.zip')
if (-not (Test-Path -LiteralPath $package)) { Invoke-WebRequest -Uri $pythonLock.url -OutFile $package -UseBasicParsing }
if ((Get-FileHash -LiteralPath $package -Algorithm SHA256).Hash.ToLowerInvariant() -ne $pythonLock.sha256) {
    throw 'Project Python package checksum mismatch.'
}
$runtimeRoot = Join-Path $toolRoot ('python-' + $pythonLock.version)
$executable = Join-Path $runtimeRoot 'python.exe'
if (-not (Test-Path -LiteralPath $executable)) { Expand-Archive -LiteralPath $package -DestinationPath $runtimeRoot }
# Verify the runtime files against the pinned package, including its standard library.
Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip = [IO.Compression.ZipFile]::OpenRead($package)
try {
    foreach ($entry in $zip.Entries) {
        if ($entry.Name.Length -eq 0) { continue }
        $relativePath = $entry.FullName.Replace('/', [IO.Path]::DirectorySeparatorChar)
        $runtimeFile = Join-Path $runtimeRoot $relativePath
        if (-not (Test-Path -LiteralPath $runtimeFile -PathType Leaf)) { throw 'Project Python runtime is incomplete.' }
        $hasher = [Security.Cryptography.SHA256]::Create()
        $stream = $entry.Open()
        try { $expectedHash = ([BitConverter]::ToString($hasher.ComputeHash($stream))).Replace('-','').ToLowerInvariant() }
        finally { $stream.Dispose(); $hasher.Dispose() }
        if ((Get-FileHash -LiteralPath $runtimeFile -Algorithm SHA256).Hash.ToLowerInvariant() -ne $expectedHash) {
            throw 'Project Python runtime differs from the pinned package.'
        }
    }
} finally { $zip.Dispose() }
Write-Output $executable
