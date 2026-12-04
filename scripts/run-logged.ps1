# Runs a build/test command on this PC, writes the full output to a log file
# (default: local\logs\), and prints only a short failure summary.
# Usage: scripts\run-logged.ps1 -Name win32-release -Command { .\scripts\build-windows.ps1 }
param(
    [Parameter(Mandatory)][string]$Name,
    [Parameter(Mandatory)][scriptblock]$Command,
    [string]$LogDirectory
)
$portRoot = Split-Path -Parent $PSScriptRoot
if (-not $LogDirectory) { $LogDirectory = Join-Path $portRoot 'local\logs' }
New-Item -ItemType Directory -Force $LogDirectory | Out-Null
$log = Join-Path $LogDirectory ("$Name.log")
$sw = [Diagnostics.Stopwatch]::StartNew()
& $Command *>&1 | Tee-Object -FilePath $log | Out-Null
$code = if ($?) { 0 } else { 1 }
Write-Output ("[{0}] exit={1} time={2:n0}s log={3}" -f $Name, $code, $sw.Elapsed.TotalSeconds, $log)
Select-String -Path $log -Pattern 'error|FAILED|\*\*\*Failed|Tests failed|passed' |
    Select-Object -Last 15 | ForEach-Object { $_.Line }
exit $code
