param([string]$Zig='zig')
$ErrorActionPreference='Stop'
Set-Location $PSScriptRoot
New-Item -ItemType Directory -Force outputs,work | Out-Null
$env:ZIG_GLOBAL_CACHE_DIR=Join-Path $PSScriptRoot 'work/build-cache/zig'
& $Zig cc -Os -s -Wall -Wno-missing-field-initializers '-Wl,--subsystem,windows' main.c -o work/RedAlert.exe -loleacc -loleaut32 -luuid -lole32 -lshell32 -lgdi32 -luser32 -ladvapi32 -lpsapi
if($LASTEXITCODE){throw 'Build failed'}
$p=Start-Process .\work\RedAlert.exe -ArgumentList '/test' -PassThru -WindowStyle Hidden
if(!$p.WaitForExit(12000)){$p.Kill();throw 'Timeout'}
if($p.ExitCode){throw "Test failed: $($p.ExitCode)"}
& "$PSScriptRoot/test-launch.ps1" -Zig $Zig
Copy-Item .\work\RedAlert.exe .\outputs\RedAlert.exe -Force
'PASS'
