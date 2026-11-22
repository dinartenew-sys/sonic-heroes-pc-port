param(
    [Parameter(Mandatory=$true)][string]$PythonPath,
    [Parameter(Mandatory=$true)][string]$OraclePath,
    [Parameter(Mandatory=$true)][string]$ProjectRoot,
    [Parameter(Mandatory=$true)][string]$QueryTool
)
$ErrorActionPreference = 'Stop'
$buildRoot=[IO.Path]::GetFullPath((Join-Path $ProjectRoot 'build'))
$scratch=[IO.Path]::GetFullPath((Join-Path $buildRoot ('set-communication-oracle-output-safety-'+[guid]::NewGuid().ToString('N'))))
if(-not $scratch.StartsWith($buildRoot+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)) { throw 'Authored safety-test output escaped the project build directory.' }
New-Item -ItemType Directory -Path $scratch | Out-Null
$checks=0
function Check([bool]$Condition,[string]$Message) { if(-not $Condition){throw $Message}; $script:checks++ }
$createdFiles=@()
$createdDirectories=@($scratch)
try {
    foreach($testCase in @(@{Name='aggregate';Relative='summary.json';Stem='summary'},@{Name='per-input';Relative='oracle/oracle.json';Stem='oracle'},@{Name='case-only';Relative='SUMMARY.JSON';Stem='SUMMARY'},@{Name='error-log';Relative='cli-error/cli-error.log';Stem='cli-error'})) {
        $output=Join-Path $scratch $testCase.Name
        $protected=Join-Path $output $testCase.Relative
        $parent=Split-Path -Parent $protected
        New-Item -ItemType Directory -Path $parent -Force | Out-Null
        $createdDirectories+=@($parent,$output)
        [IO.File]::WriteAllBytes($protected,(New-Object byte[] 0x18000))
        $createdFiles+=$protected
        $before=(Get-FileHash -LiteralPath $protected -Algorithm SHA256).Hash
        $stdout=Join-Path $output 'stdout.txt'
        $stderr=Join-Path $output 'stderr.txt'
        $createdFiles+=@($stdout,$stderr)
        $arguments=@(('"'+$OraclePath+'"'),'--project-root',('"'+$ProjectRoot+'"'),'--input',('"'+$protected+'"'),'--cli',('"'+$QueryTool+'"'),'--output-dir',('"'+$output+'"'))
        $process=Start-Process -FilePath $PythonPath -ArgumentList $arguments -WindowStyle Hidden -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr
        if(-not $process.WaitForExit(30000)){ $process.Kill(); throw 'Authored oracle output-safety regression timed out.' }
        Check ($process.ExitCode -ne 0 -and [IO.File]::ReadAllText($stderr).Contains('aliases a protected input')) ('Oracle did not reject the protected '+$testCase.Name+' output identity.')
        Check ((Get-FileHash -LiteralPath $protected -Algorithm SHA256).Hash -eq $before) ('Oracle modified protected '+$testCase.Name+' input bytes.')
        Check (-not (Test-Path -LiteralPath (Join-Path $output ($testCase.Stem+'/ids.queries')))) ('Oracle wrote query data before rejecting '+$testCase.Name+' output identity.')
        $unexpected=@(Get-ChildItem -LiteralPath $output -Recurse -File|Where-Object{$_.FullName -notin @($protected,$stdout,$stderr)})
        Check ($unexpected.Count -eq 0) ('Oracle wrote other output before rejecting '+$testCase.Name+' output identity.')
    }
    Write-Output ('SET communication oracle output safety: '+$checks+' authored end-to-end checks passed.')
} finally {
    foreach($path in $createdFiles){if(Test-Path -LiteralPath $path){Remove-Item -LiteralPath $path -Force}}
    # Remove only the explicitly created empty directories. Preserve unexpected
    # outputs for inspection if a regression produced them; never recurse.
    foreach($path in ($createdDirectories|Select-Object -Unique|Sort-Object {$_.Length} -Descending)) {
        if((Test-Path -LiteralPath $path) -and @(Get-ChildItem -LiteralPath $path -Force).Count -eq 0){Remove-Item -LiteralPath $path}
    }
}
