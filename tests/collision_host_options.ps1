param([Parameter(Mandatory=$true)][string]$HostPath, [Parameter(Mandatory=$true)][string]$InspectorPath, [Parameter(Mandatory=$true)][string]$Fixture)
$ErrorActionPreference = 'Stop'
$scratch = Join-Path ([IO.Path]::GetTempPath()) ('heroes-collision-options-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $scratch | Out-Null
$source = Join-Path $scratch 'authored.cl'
$reportAlias = Join-Path $scratch 'report.json'
$captureAlias = Join-Path $scratch 'capture.bmp'
$checks = 0
function Reject([string[]]$Arguments) {
    $quoted = @($Arguments | ForEach-Object { '"' + $_ + '"' })
    $process = Start-Process -FilePath $HostPath -ArgumentList $quoted -WindowStyle Hidden -PassThru
    if (-not $process.WaitForExit(15000)) { $process.Kill(); throw 'Invalid options did not fail promptly in headless mode.' }
    if ($process.ExitCode -eq 0) { throw ('Invalid collision options succeeded: ' + ($Arguments -join ' ')) }
    $script:checks++
}
try {
    Copy-Item -LiteralPath $Fixture -Destination $source
    $originalHash = (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash
    Reject @('--collision-self-test')
    Reject @('--model-self-test', '--collision', $source)
    Reject @('--collision-self-test', '--collision', $source, '--world', $source)
    Reject @('--collision-self-test', '--collision', $source, '--native')
    Reject @('--collision-self-test', '--collision', $source, '--texture-index', '0')
    Reject @('--collision-self-test', '--collision', $source, '--model-textures', $source)
    Reject @('--collision-self-test', '--collision', $source, '--world-textures', $source)
    $linksCreated = $false
    try {
        New-Item -ItemType HardLink -Path $reportAlias -Target $source | Out-Null
        New-Item -ItemType HardLink -Path $captureAlias -Target $source | Out-Null
        $linksCreated = $true
    } catch {
        if ($_.Exception -is [System.UnauthorizedAccessException] -or $_.CategoryInfo.Category -eq 'PermissionDenied') { Write-Output 'SKIP: sandbox denied creation of authored hard-link aliases.' }
        else { throw }
    }
    if ($linksCreated) {
        Reject @('--collision-self-test', '--collision', $source, '--report', $reportAlias)
        Reject @('--collision-self-test', '--collision', $source, '--capture', $captureAlias)
    }
    if ((Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash -ne $originalHash) { throw 'A rejected collision output modified its input.' }
    $checks++
    $caseReport = Join-Path $scratch 'summary.json'
    & $InspectorPath --input $source --report $caseReport --dump (Join-Path $scratch 'SUMMARY.json') 2>$null | Out-Null
    if ($LASTEXITCODE -eq 0 -or (Test-Path -LiteralPath $caseReport)) { throw 'Case-only collision outputs were not rejected before writing.' }
    $checks++
    Write-Output ('Collision host option checks: ' + $checks + ' passed; hard-link aliases checked: ' + $linksCreated)
} finally {
    foreach ($path in @($reportAlias, $captureAlias, $source, (Join-Path $scratch 'summary.json'), (Join-Path $scratch 'SUMMARY.json'))) { if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path -Force } }
    Remove-Item -LiteralPath $scratch
}
