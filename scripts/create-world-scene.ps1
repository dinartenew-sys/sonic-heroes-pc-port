param(
    [ValidateSet('Debug', 'Release')][string]$Configuration = 'Release',
    [string]$BuildDirectory,
    [switch]$IncludeSkyShells
)
$ErrorActionPreference = 'Stop'
$portRoot = Split-Path -Parent $PSScriptRoot
$buildRoot = if ($BuildDirectory) { [IO.Path]::GetFullPath($BuildDirectory) } else { Join-Path $portRoot 'build\win32' }
$archiveTool = Join-Path $buildRoot ($Configuration + '\HeroesArchive.exe')
if (-not (Test-Path -LiteralPath $archiveTool)) { throw 'Build the Windows archive tools first.' }
$archive = Join-Path $portRoot 'orig\G9SE8P\disc\files\s01.one'
$texture = Join-Path $portRoot 'orig\G9SE8P\disc\files\textures\s01.txd'
if (-not (Test-Path -LiteralPath $texture)) { throw 'The local Seaside texture dictionary is required.' }
$sceneDirectory = Join-Path $portRoot 'build\world-scene-validation'
$resourceDirectory = Join-Path $sceneDirectory 'resources'
New-Item -ItemType Directory -Force -Path $resourceDirectory | Out-Null
$indexPath = Join-Path $sceneDirectory 'archive-index.json'
& $archiveTool --input $archive --report $indexPath | Out-Null
if ($LASTEXITCODE -ne 0) { throw 'Seaside archive inspection failed.' }
$index = Get-Content -LiteralPath $indexPath -Raw | ConvertFrom-Json
# These two portable files are independently audited textured geometry. The
# other portable BSPs have no named textures and have no proven visible role.
$selected = @($index.entries | Where-Object { [IO.Path]::GetExtension($_.name) -ieq '.RG1' -or $_.name -in @('S01_ONS_10.BSP', 'S01_ON_03.BSP') } | Sort-Object name)
if (-not $IncludeSkyShells) { $selected = @($selected | Where-Object { $_.name -notlike 'S01_DN_*' }) }
if ($selected.Count -eq 0 -or $selected.Count -gt 128) { throw 'Selected resource count is outside the preview scene budget.' }
$lines = @('# Authored resource collection with identity transforms; original visibility and stage boot are not implemented.', 'heroes_scene 2', ('assets "' + $portRoot.Replace('\', '/') + '"'))
foreach ($entry in $selected) {
    $name = [string]$entry.name
    if ([IO.Path]::GetFileName($name) -cne $name -or $name.Contains('"') -or $name.Contains('\') -or $name.Contains('/')) { throw 'Unsafe archive basename.' }
    $destination = Join-Path $resourceDirectory $name
    & $archiveTool --input $archive --entry $entry.id --output $destination | Out-Null
    if ($LASTEXITCODE -ne 0) { throw ('Resource extraction failed: ' + $name) }
    $kind = if ([IO.Path]::GetExtension($name) -ieq '.RG1') { 'native_world' } else { 'world' }
    $lines += '{0} "{1}" "build/world-scene-validation/resources/{1}" "orig/G9SE8P/disc/files/textures/s01.txd" 0 0 0 0 0 0 1' -f $kind, $name
}
$scenePath = Join-Path $sceneDirectory $(if ($IncludeSkyShells) { 'seaside-with-sky-shells.scene' } else { 'seaside-resources.scene' })
[IO.File]::WriteAllText($scenePath, ($lines -join "`n") + "`n", (New-Object Text.UTF8Encoding($false)))
Write-Output $scenePath
