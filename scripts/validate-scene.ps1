param([switch]$Hardware)
$ErrorActionPreference = 'Stop'
$portRoot = Split-Path -Parent $PSScriptRoot
& (Join-Path $PSScriptRoot 'verify-reference.ps1')
$scenePath = & (Join-Path $PSScriptRoot 'create-prop-scene.ps1')
$sceneDirectory = Split-Path -Parent $scenePath
$hostBinary = Join-Path $portRoot 'build\win32\Release\HeroesPortHost.exe'
if (-not (Test-Path -LiteralPath $hostBinary)) { throw 'Build the Windows host first.' }
$gpuReport = Join-Path $sceneDirectory 'gpu.json'
$gpuCapture = Join-Path $sceneDirectory 'gpu.bmp'
$gpuArguments = @('--scene-self-test','--scene',('"' + $scenePath + '"'),
    '--report',('"' + $gpuReport + '"'),'--capture',('"' + $gpuCapture + '"'))
$gpuProcess = Start-Process -FilePath $hostBinary -ArgumentList $gpuArguments -WindowStyle Hidden -PassThru -Wait
if ($gpuProcess.ExitCode -ne 0) { throw 'Scene GPU test failed; inspect the ignored report.' }
$gpu = Get-Content -LiteralPath $gpuReport -Raw | ConvertFrom-Json
if (-not $gpu.passed -or $gpu.scene_objects -ne 9) { throw 'Scene GPU check did not validate the authored nine-object preview.' }
if ($Hardware) {
    $hardwareReport = Join-Path $sceneDirectory 'hardware.json'
    $hardwareCapture = Join-Path $sceneDirectory 'hardware.bmp'
    $hardwareArguments = @('--scene',('"' + $scenePath + '"'),'--frames','120',
        '--report',('"' + $hardwareReport + '"'),'--capture',('"' + $hardwareCapture + '"'))
    $hardwareProcess = Start-Process -FilePath $hostBinary -ArgumentList $hardwareArguments -WindowStyle Hidden -PassThru -Wait
    if ($hardwareProcess.ExitCode -ne 0) { throw 'Hardware scene run failed.' }
    $hardwareResult = Get-Content -LiteralPath $hardwareReport -Raw | ConvertFrom-Json
    if (-not $hardwareResult.passed -or $hardwareResult.frames -ne 120 -or $hardwareResult.scene_objects -ne 9) { throw 'Hardware scene did not complete its bounded run.' }
    Write-Output ('Hardware scene: ' + $hardwareResult.adapter)
}
Write-Output ('Authored scene verified: {0} objects, {1} vertices, {2} triangles.' -f $gpu.scene_objects,$gpu.model_vertices,$gpu.model_triangles)
