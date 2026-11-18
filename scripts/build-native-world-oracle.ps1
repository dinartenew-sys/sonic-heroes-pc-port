param([string]$ProjectRoot = (Split-Path -Parent $PSScriptRoot))
$ErrorActionPreference = 'Stop'
$projectDirectory = [System.IO.Path]::GetFullPath($ProjectRoot)
$workDirectory = Join-Path $projectDirectory 'local\native-world-oracle'
$sourceDirectory = Join-Path $workDirectory 'sources'
$adapter = Join-Path $projectDirectory 'tools\native_world_oracle\Program.cs'
if (-not (Test-Path -LiteralPath $adapter -PathType Leaf)) { throw "Missing authored adapter: $adapter" }
New-Item -ItemType Directory -Path $sourceDirectory -Force | Out-Null
$commit = '7df8dee1a27ede0cf9164245214d7c9c3afbf99a'
$sources = @(
    @{ Name = 'NativeDataGC.cs'; Path = 'RenderWareFile/Other/NativeDataGC.cs'; Hash = '7115e57919ae227fc2671a9d0b14f28a114c7e46da9bd9a01a82f167e12744f3' },
    @{ Name = 'Shared.cs'; Path = 'RenderWareFile/Shared.cs'; Hash = 'debf7917ef05dac8bb293d35a733843afc2d1fef2ac4f5dbf613a683b9c59e82' },
    @{ Name = 'Color.cs'; Path = 'RenderWareFile/Other/Color.cs'; Hash = '94aa5c6e848184ee0819c5d911e4e894c6676c9fb09e95f2b9b53a318e92869e' },
    @{ Name = 'Vertex2.cs'; Path = 'RenderWareFile/Other/Vertex2.cs'; Hash = '7ea6d640e5c389b7a3ec67d9be7bb084fadfd8b6159da3fce40462d443193706' },
    @{ Name = 'Vertex3.cs'; Path = 'RenderWareFile/Other/Vertex3.cs'; Hash = 'e9abdc8ed3968f50ecf654dee5700ec9fd1132f1fc503d370925abeecfe2a09a' }
)
$sourceHashes = @{}
$compilerInputs = @($adapter)
foreach ($source in $sources) {
    $destination = Join-Path $sourceDirectory $source.Name
    if (-not (Test-Path -LiteralPath $destination -PathType Leaf)) {
        $temporary = Join-Path $sourceDirectory ($source.Name + '.' + [guid]::NewGuid().ToString('N') + '.partial')
        try {
            Invoke-WebRequest -Uri "https://raw.githubusercontent.com/igorseabra4/RenderWareFile/$commit/$($source.Path)" -OutFile $temporary
            if ((Get-FileHash -LiteralPath $temporary -Algorithm SHA256).Hash.ToLowerInvariant() -ne $source.Hash) {
                throw "Downloaded source hash mismatch: $($source.Name)"
            }
            Move-Item -LiteralPath $temporary -Destination $destination
        } finally {
            if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary -Force }
        }
    }
    $actualHash = (Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash.ToLowerInvariant()
    if ($actualHash -ne $source.Hash) { throw "Cached source hash mismatch: $($source.Name)" }
    $sourceHashes[$source.Name] = $actualHash
    $compilerInputs += $destination
}
$compiler = (Get-Command csc.exe -ErrorAction SilentlyContinue | Select-Object -First 1 -ExpandProperty Source)
if (-not $compiler) {
    $installer = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path -LiteralPath $installer -PathType Leaf) {
        $compiler = (& $installer -latest -products '*' -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\Roslyn\csc.exe' | Select-Object -First 1)
    }
}
if (-not $compiler -or -not (Test-Path -LiteralPath $compiler -PathType Leaf)) {
    throw 'No installed Roslyn csc.exe found. Install/repair Visual Studio Build Tools separately; this script does not install an SDK.'
}
$executable = Join-Path $workDirectory 'RenderWareFileNativeOracle.exe'
& $compiler /nologo /target:exe /optimize+ /deterministic+ "/out:$executable" @compilerInputs | ForEach-Object { Write-Host $_ }
if ($LASTEXITCODE -ne 0) { throw "Oracle compiler failed with exit code $LASTEXITCODE" }
$manifest = @{
    schema_version = 1
    project = 'RenderWareFile'
    commit = $commit
    sources = $sourceHashes
    adapter_sha256 = (Get-FileHash -LiteralPath $adapter -Algorithm SHA256).Hash.ToLowerInvariant()
    executable_sha256 = (Get-FileHash -LiteralPath $executable -Algorithm SHA256).Hash.ToLowerInvariant()
    compiler = $compiler
    original_constructor_unmodified = $true
    fix_flag = $false
}
$manifest | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $workDirectory 'build-manifest.json') -Encoding utf8
Write-Output $executable
