param([Parameter(Mandatory=$true)][string]$TeamTool,
      [Parameter(Mandatory=$true)][string]$CollisionTool,
      [Parameter(Mandatory=$true)][string]$OutputDirectory)
$ErrorActionPreference='Stop'
$scratch=Join-Path ([IO.Path]::GetFullPath($OutputDirectory)) ([guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $scratch -Force | Out-Null
$ground=Join-Path $scratch 'floor.cl'
$prefix=Join-Path $scratch 's01'
[IO.File]::WriteAllBytes(($prefix+'_PB.bin'),[byte[]]::new(0x18000))
& $CollisionTool --write-action-floor $ground
if ($LASTEXITCODE) { throw 'Solid session terrain fixture failed' }
& $TeamTool $prefix $ground
if ($LASTEXITCODE) { throw 'Solid session checks failed' }
$death=Join-Path $scratch 'death-box.cl'
& $CollisionTool --write-death-box $death
if ($LASTEXITCODE) { throw 'Death box fixture failed' }
& $TeamTool --death $prefix $ground $death
if ($LASTEXITCODE) { throw 'Session death checks failed' }
