param(
    [Parameter(Mandatory = $true)][string]$ScriptPath,
    [string[]]$ScriptArguments = @()
)
$ErrorActionPreference = 'Stop'
$python = & (Join-Path $PSScriptRoot 'get-python.ps1')
$scriptFile = (Resolve-Path -LiteralPath $ScriptPath).Path
# The official embedded runtime has an isolated search path. Add only the
# explicitly requested script's directory for imports between our test helpers.
$bootstrap = 'import os,runpy,sys; script=os.path.abspath(sys.argv[1]); arguments=sys.argv[2:]; sys.path.insert(0,os.path.dirname(script)); sys.argv=[script]+arguments; runpy.run_path(script,run_name="__main__")'
& $python -c $bootstrap $scriptFile @ScriptArguments
if ($LASTEXITCODE -ne 0) { throw ('Python diagnostic failed with exit code ' + $LASTEXITCODE) }
