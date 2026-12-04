param(
    [ValidateSet('Debug','Release')][string]$Configuration = 'Release',
    [ValidateRange(0, 256)][int]$Jobs = [Math]::Max(1, [Environment]::ProcessorCount - 4),
    [string]$BuildDirectory,
    [ValidateSet('Win32','x64')][string]$Architecture = 'Win32',
    [string]$Generator = 'Visual Studio 18 2026',
    [switch]$Asan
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
$configureArguments = @('-S', $portRoot, '-B', $buildRoot, '-G', $Generator, '-A', $platform)
if ($Asan) { $configureArguments += '-DCMAKE_CXX_FLAGS_DEBUG=/Zi /Ob0 /Od /fsanitize=address' }
& $cmakeExe @configureArguments
if ($LASTEXITCODE -ne 0) { throw 'Host configuration failed.' }
$buildArguments = @('--build', $buildRoot, '--config', $Configuration, '--parallel')
if ($Jobs -gt 0) { $buildArguments += [string]$Jobs }
$buildArguments += @('--', '/nodeReuse:false')
& $cmakeExe @buildArguments
if ($LASTEXITCODE -ne 0) { throw 'Host build failed.' }
$ctestExe = Join-Path (Split-Path -Parent $cmakeExe) 'ctest.exe'
$ctestJobs = if ($Jobs -gt 0) { $Jobs } else { [Environment]::ProcessorCount }
& $ctestExe --test-dir $buildRoot -C $Configuration --output-on-failure --parallel $ctestJobs
if ($LASTEXITCODE -ne 0) { throw 'Host execution or rendering checks failed.' }
Write-Output ('Host build and checks passed: ' + (Join-Path $buildRoot "$Configuration\HeroesPortHost.exe"))
