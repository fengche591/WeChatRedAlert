param([string]$Zig='zig')
$ErrorActionPreference='Stop'
Set-Location $PSScriptRoot
$testDir=Join-Path $PSScriptRoot ('work\launch test '+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $testDir | Out-Null
$stub=Join-Path $testDir Weixin.exe
$binary=Join-Path $PSScriptRoot 'work\RedAlert.exe'
$log=Join-Path $testDir 'started.txt'
@"
#include <windows.h>
#include <stdio.h>
#include <string.h>
int main(int argc,char **argv){
  if(argc!=2 || strcmp(argv[1],"--scene=desktop"))return 2;
  WCHAR path[MAX_PATH];GetModuleFileNameW(NULL,path,MAX_PATH);
  wcscpy(wcsrchr(path,92)+1,L"started.txt");
  WCHAR dir[MAX_PATH];GetCurrentDirectoryW(MAX_PATH,dir);
  WCHAR expected[MAX_PATH];wcscpy(expected,path);*wcsrchr(expected,92)=0;
  if(_wcsicmp(dir,expected))return 4;
  FILE *out=_wfopen(path,L"a");if(!out)return 3;
  fputs("wechat\n",out);fclose(out);return 0;
}
"@ | Set-Content -Encoding ascii "$testDir\mock.c"
& $Zig cc -Os '-Wl,--subsystem,windows' "$testDir\mock.c" -o $stub
if($LASTEXITCODE){throw 'Stub build failed'}
if(Get-Process RedAlert -ErrorAction SilentlyContinue){throw 'Exit RedAlert from the tray before testing.'}
function Assert-TrayOnly($proc){
  $proc.Refresh()
  if($proc.HasExited -or $proc.MainWindowHandle -ne [IntPtr]::Zero){throw 'Startup must be silent'}
}
function Assert-LaunchCount($count){
  for($i=0;$i -lt 40;$i++){
    if((Test-Path $log) -and @(Get-Content $log).Count -eq $count){return}
    Start-Sleep -Milliseconds 100
  }
  throw 'Weixin launch not forwarded'
}
$argsForShortcut='/wechat "'+$stub+'"'
$link=Join-Path $testDir 'WeChat.lnk'
$shell=New-Object -ComObject WScript.Shell
$shortcut=$shell.CreateShortcut($link)
$shortcut.TargetPath=$binary
$shortcut.Arguments=$argsForShortcut
$shortcut.Save()
$primary=Start-Process $link -WindowStyle Hidden -PassThru
try{
  Assert-LaunchCount 1
  Start-Sleep -Seconds 2
  Assert-TrayOnly $primary
  foreach($argument in @($argsForShortcut,'/tray')){
    $duplicate=Start-Process $binary -WindowStyle Hidden -ArgumentList $argument -PassThru
    if(!$duplicate.WaitForExit(5000) -or $duplicate.ExitCode){throw 'Duplicate instance'}
  }
  Assert-LaunchCount 2
  $duplicate=Start-Process $binary -WindowStyle Hidden -PassThru
  if(!$duplicate.WaitForExit(5000) -or $duplicate.ExitCode){throw 'Duplicate direct launch'}
  Start-Sleep -Milliseconds 800
  Assert-TrayOnly $primary
}finally{if(!$primary.HasExited){$primary.Kill();$primary.WaitForExit()}}
$direct=Start-Process $binary -WindowStyle Hidden -PassThru
try{Start-Sleep -Seconds 2;Assert-TrayOnly $direct}
finally{if(!$direct.HasExited){$direct.Kill();$direct.WaitForExit()}}
if(@(Get-Content $log).Count -ne 2){throw 'Unexpected Weixin launch'}
'PASS: desktop launch, second click, single instance, tray-only start'
