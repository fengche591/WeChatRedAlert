param([string]$Group='test',[ValidateRange(1,1800)][int]$Seconds=900,[switch]$SelfTest)
$ErrorActionPreference='Stop'
function Get-Signal([string]$Title,[string]$Body,[string]$Target) {
    if (!$Target -or $Title -cne $Target) {return 'unmatched'}
    if ($Body -cmatch '^(?:[^\r\n]{1,80}[:：]\s*)?\[(?:微信)?红包\]') {return 'candidate'}
    return 'group'
}
function Get-WindowState([array]$Processes) {
    if (!$Processes.Count) {return 'offline'}
    foreach($item in $Processes){if($item.MainWindowHandle -ne [IntPtr]::Zero){return 'window'}}
    return 'no-main-window'
}
if ($SelfTest) {
    if((Get-WindowState @()) -ne 'offline'){throw 'offline check'}
    $hidden=[pscustomobject]@{MainWindowHandle=[IntPtr]::Zero}
    $visible=[pscustomobject]@{MainWindowHandle=[IntPtr]133174}
    if((Get-WindowState @($hidden)) -ne 'no-main-window'){throw 'hidden check'}
    if((Get-WindowState @($hidden,$visible)) -ne 'window'){throw 'window check'}
    $tests=@(
        @('test','小王: [微信红包]恭喜发财','candidate'),
        @('test','[红包]','candidate'),
        @('Test','[红包]','unmatched'),
        @('test2','[红包]','unmatched'),
        @('test','什么时候发红包','group'),
        @('test','已领取[微信红包]','group'),
        @('微信','test','unmatched')
    )
    foreach($case in $tests){
        if((Get-Signal $case[0] $case[1] 'test') -ne $case[2]){throw 'classification failed'}
    }
    "PASS $($tests.Count+3)"
    return
}
Add-Type -AssemblyName System.Runtime.WindowsRuntime
$l=[Windows.UI.Notifications.Management.UserNotificationListener,Windows.UI.Notifications.Management,ContentType=WindowsRuntime]::Current
if($l.GetAccessStatus().ToString() -ne 'Allowed'){throw 'Notification access unavailable'}
$t=[Windows.UI.Notifications.UserNotification,Windows.UI.Notifications,ContentType=WindowsRuntime]
$m=[System.WindowsRuntimeSystemExtensions].GetMethods() | Where-Object {$_.Name -eq 'AsTask' -and $_.IsGenericMethod -and $_.GetParameters().Count -eq 1 -and $_.GetGenericArguments().Count -eq 1} | Select-Object -First 1
$method=$m.MakeGenericMethod([System.Collections.Generic.IReadOnlyList`1].MakeGenericType($t))
$kind=[Windows.UI.Notifications.NotificationKinds,Windows.UI.Notifications,ContentType=WindowsRuntime]::Toast
$latest=Get-ChildItem E:\xwechat_files -Directory | ForEach-Object {
    Get-ChildItem -LiteralPath (Join-Path $_.FullName db_storage\message) -Filter 'message_*.db*' -ErrorAction SilentlyContinue
} | Where-Object {$_.Name -match '^message_\d+\.db(-wal)?$'} | Sort-Object LastWriteTimeUtc -Descending | Select-Object -First 1
if(!$latest){throw 'No message file metadata available'}
$folder=$latest.DirectoryName
$seen=@{}
$begin=[DateTimeOffset]::Now
$deadline=$begin.AddSeconds($Seconds)
$last=0
$state=''
$errors=0
$checks=0
function Write-ProbeEvent($label) {Write-Output ("{0:HH:mm:ss} {1}" -f (Get-Date),$label)}
do {
    $window=Get-WindowState @(Get-Process Weixin -ErrorAction SilentlyContinue)
    if($state -ne $window){Write-ProbeEvent $window;$state=$window}
    $stamp=0
    foreach($file in [IO.Directory]::EnumerateFiles($folder,'message_*.db*')){
        if([IO.Path]::GetFileName($file) -match '^message_\d+\.db(-wal)?$'){
            $stamp=[Math]::Max([long]$stamp,[IO.File]::GetLastWriteTimeUtc($file).Ticks)
        }
    }
    if($last -and $stamp -gt $last){Write-ProbeEvent 'db-write'}
    $last=$stamp
    try {
        $op=$l.GetNotificationsAsync($kind)
        $task=$method.Invoke($null,@($op))
        if(!$task.Wait(3000)){throw 'timeout'}
        foreach($u in $task.Result){
            if($u.CreationTime -lt $begin){continue}
            if($u.AppInfo.DisplayInfo.DisplayName -notin @('微信','WeChat','Weixin') -and $u.AppInfo.AppUserModelId -notmatch 'Tencent[.\\](Weixin|WeChat)'){continue}
            $key="$($u.Id)/$($u.CreationTime.Ticks)"
            if($seen.ContainsKey($key)){continue}
            $signal='unmatched'
            foreach($b in $u.Notification.Visual.Bindings){
                $lines=@($b.GetTextElements() | ForEach-Object {$_.Text})
                $signal=Get-Signal $lines[0] (($lines | Select-Object -Skip 1) -join ' ') $Group
                $lines=$null
                if($signal -ne 'unmatched'){break}
            }
            $seen[$key]=$true
            Write-ProbeEvent "wechat-$signal"
        }
        $checks++
        if($checks -eq 1){Write-ProbeEvent "ready seconds=$Seconds"}
    } catch {
        $errors++
        if($errors -eq 1){Write-ProbeEvent "query-error line=$($_.InvocationInfo.ScriptLineNumber)"}
        if(!$checks -or $errors -ge 5){throw 'Listener unavailable'}
    }
    Start-Sleep -Milliseconds 400
} while([DateTimeOffset]::Now -lt $deadline)
Write-ProbeEvent "finished checks=$checks errors=$errors"
