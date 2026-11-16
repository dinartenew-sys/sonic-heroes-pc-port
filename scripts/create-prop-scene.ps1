param()
$ErrorActionPreference = 'Stop'
$portRoot = Split-Path -Parent $PSScriptRoot
$assetRoot = Join-Path $portRoot 'orig\G9SE8P\disc\files'
$sceneDirectory = Join-Path $portRoot 'build\scene-validation'
New-Item -ItemType Directory -Force -Path $sceneDirectory | Out-Null
$assetText = $assetRoot.Replace('\', '/')
$lines = @('# Authored preview layout; not original stage placement.', 'heroes_scene 1', ('assets "' + $assetText + '"'))
$instances = @(
    @{Name='left'; X=-48; Y=0; Z=0; Angle=-20; Scale=1},
    @{Name='center'; X=0; Y=0; Z=12; Angle=0; Scale=1.25},
    @{Name='right'; X=48; Y=0; Z=-8; Angle=35; Scale=0.85}
)
foreach ($instance in $instances) {
    foreach ($part in @('Base', 'Handle', 'Top')) {
        $lines += 'object "{0}-{1}" "obj09_PropellerLeaf{1}.dff" "textures/stg09.txd" {2} {3} {4} 0 {5} 0 {6}' -f
            $instance.Name,$part,$instance.X,$instance.Y,$instance.Z,$instance.Angle,$instance.Scale.ToString([Globalization.CultureInfo]::InvariantCulture)
    }
}
$scenePath = Join-Path $sceneDirectory 'propeller.scene'
[IO.File]::WriteAllText($scenePath,($lines -join "`n") + "`n",(New-Object Text.UTF8Encoding($false)))
Write-Output $scenePath
