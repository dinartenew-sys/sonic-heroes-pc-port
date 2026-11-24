param(
    [ValidateSet('Debug','Release')][string]$Configuration = 'Release',
    [ValidateRange(0, 256)][int]$Jobs = 1,
    [string]$BuildDirectory,
    [ValidateSet('Win32','x64')][string]$Architecture = 'Win32'
)
$ErrorActionPreference = 'Stop'
$portRoot = Split-Path -Parent $PSScriptRoot
$cmakeCommand = Get-Command cmake -ErrorAction SilentlyContinue
if ($cmakeCommand) { $cmakeExe = $cmakeCommand.Source } else {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (-not (Test-Path -LiteralPath $vswhere)) { throw 'Install Visual Studio C++ Build Tools with CMake support.' }
    $cmakeExe = & $vswhere -latest -products '*' -find 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe' | Select-Object -First 1
    if (-not $cmakeExe) { throw 'Visual Studio CMake support was not found.' }
}
$buildRoot = if ($BuildDirectory) { [IO.Path]::GetFullPath($BuildDirectory) } else { Join-Path $portRoot ('build\' + $Architecture.ToLowerInvariant()) }
$platform = if ($Architecture -eq 'Win32') { 'Win32' } else { 'x64' }
& $cmakeExe -S $portRoot -B $buildRoot -G 'Visual Studio 17 2022' -A $platform
if ($LASTEXITCODE -ne 0) { throw 'Host configuration failed.' }
$buildArguments = @('--build', $buildRoot, '--config', $Configuration, '--parallel')
if ($Jobs -gt 0) { $buildArguments += [string]$Jobs }
$buildArguments += @('--', '/nodeReuse:false')
& $cmakeExe @buildArguments
if ($LASTEXITCODE -ne 0) { throw 'Host build failed.' }
$ctestExe = Join-Path (Split-Path -Parent $cmakeExe) 'ctest.exe'
& $ctestExe --test-dir $buildRoot -C $Configuration --output-on-failure
if ($LASTEXITCODE -ne 0) { throw 'Host execution or rendering checks failed.' }
Write-Output ('Host build and checks passed: ' + (Join-Path $buildRoot "$Configuration\HeroesPortHost.exe"))
