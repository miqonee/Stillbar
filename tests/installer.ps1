param(
    [Parameter(Mandatory)][string]$OutputDirectory,
    [switch]$CleanRunner
)
$ErrorActionPreference='Stop'
$artifacts=(Resolve-Path -LiteralPath $OutputDirectory).Path
$installer=Join-Path $artifacts 'Stillbar-Setup.exe'
$staging=Join-Path $artifacts 'Stillbar'
$testDir=Join-Path $PSScriptRoot ('..\build\installer-test-'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $testDir | Out-Null
$testDir=(Resolve-Path -LiteralPath $testDir).Path
$install=Join-Path $testDir 'Stillbar тест'
$exe=Join-Path $install 'Stillbar.exe'
$ini=Join-Path $install 'settings.ini'
$backup=Join-Path $install 'settings.before-update.ini'
$custom=Join-Path $install 'keep-me.txt'
$uninstaller=Join-Path $install 'Uninstall.exe'
$uninstallKey='HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\Stillbar'
$browserKey='HKCU:\Software\Chromium\NativeMessagingHosts\org.stillbar.media'
$chromeKey='HKCU:\Software\Google\Chrome\NativeMessagingHosts\org.stillbar.media'
function Invoke-StillbarSetup([string]$Options,[switch]$ExpectFailure){
    $start=[Diagnostics.ProcessStartInfo]::new()
    $start.FileName=$installer
    $start.Arguments="/S $Options /D=$install"
    $start.UseShellExecute=$false
    $start.CreateNoWindow=$true
    $process=[Diagnostics.Process]::Start($start)
    if(!$process.WaitForExit(45000)){throw 'Setup timed out'}
    if($ExpectFailure){
        if($process.ExitCode -ne 12){throw "Rollback test failed with code $($process.ExitCode)"}
    }elseif($process.ExitCode -ne 0){throw "Setup exited with code $($process.ExitCode)"}
}
function Assert-StillbarFiles {
    foreach($file in Get-ChildItem -LiteralPath $staging -File -Recurse){
        $target=Join-Path $install $file.FullName.Substring($staging.Length+1)
        if((Get-FileHash -LiteralPath $file.FullName).Hash -ne (Get-FileHash -LiteralPath $target).Hash){throw "Payload mismatch in $target"}
    }
    if((Get-FileHash -LiteralPath $ini).Hash -ne $iniHash -or !(Test-Path -LiteralPath $custom)){throw 'Unexpected settings change'}
    if((Get-FileHash -LiteralPath $backup).Hash -ne $iniHash){throw 'Incorrect pre-update backup'}
}
New-Item -ItemType Directory -Path $install | Out-Null
[IO.File]::WriteAllLines($ini,@('[Appearance]','Radius=19','Opacity=29','Opacity0=57','Opacity1=58','PopupOpacity=58',
    'AppsAutoSize=0','AppsWidth=672','[Window]','Width=832','Height=681','[Future]','PreserveMe=42'))
[IO.File]::WriteAllText($custom,'keep')
$iniHash=(Get-FileHash -LiteralPath $ini).Hash
if($CleanRunner){
    if($env:GITHUB_ACTIONS -ne 'true' -or $env:RUNNER_ENVIRONMENT -ne 'github-hosted' -or
       (Test-Path -LiteralPath $uninstallKey) -or (Test-Path -LiteralPath $browserKey) -or (Test-Path -LiteralPath $chromeKey)){
        throw 'The full installation test needs a fresh GitHub-hosted runner.'
    }
    Invoke-StillbarSetup ''
    Assert-StillbarFiles
    if(Test-Path -LiteralPath $chromeKey){throw 'Setup must leave Chrome disabled by default'}
    if(!(Test-Path -LiteralPath $uninstaller) -or !(Test-Path -LiteralPath $browserKey) -or
       !(Test-Path -LiteralPath "$env:LOCALAPPDATA\Stillbar\Browser\Extension\manifest.json")){
       throw 'Missing uninstall or browser registration'
    }
}else{
    [IO.File]::WriteAllText($exe,'previous')
}
Invoke-StillbarSetup '/UPDATE=inactive'
Assert-StillbarFiles
if(!$CleanRunner -and (Test-Path -LiteralPath $uninstaller)){throw 'Portable update installed an uninstaller'}
$lockedBackup=[IO.File]::Open($backup,'Open','Read','Read')
try{
    Invoke-StillbarSetup '/UPDATE=inactive' -ExpectFailure
    Assert-StillbarFiles
}finally{$lockedBackup.Dispose()}
$original=[IO.File]::ReadAllBytes($exe)
[IO.File]::WriteAllText($exe,'previous version')
$locked=[IO.File]::Open((Join-Path $install 'Stillbar.Core.dll'),'Open','Read','Read')
try{
    Invoke-StillbarSetup '/UPDATE=inactive' -ExpectFailure
    if([IO.File]::ReadAllText($exe) -ne 'previous version'){throw 'Previous EXE was not restored'}
}finally{$locked.Dispose()}
[IO.File]::WriteAllBytes($exe,$original)
Assert-StillbarFiles
Invoke-StillbarSetup '/UPDATE=inactive'
Assert-StillbarFiles
Write-Output 'PASS: in-place update, locked backup, locked DLL rollback, retry and byte-identical settings'
if($CleanRunner){
    # Exercise the PID handoff on an isolated desktop. The player stays disabled.
    $client=Start-Process -FilePath (Get-Process -Id $PID).Path -WindowStyle Hidden -PassThru `
        -ArgumentList '-NoProfile -NonInteractive -Command "Start-Sleep -Seconds 2"'
    Invoke-StillbarSetup "/UPDATE=inactive /WAITPID=$($client.Id)"
    if(!$client.HasExited){throw 'Setup did not wait for the old process'}
    $deadline=[DateTime]::UtcNow.AddSeconds(15)
    do {
        $app=Get-Process -Name Stillbar -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $exe }
        if($app -and $app.MainWindowHandle){break}
        Start-Sleep -Milliseconds 200
    }while([DateTime]::UtcNow -lt $deadline)
    if(!$app -or !$app.MainWindowHandle){throw 'Stillbar did not relaunch'}
    . (Join-Path $PSScriptRoot 'settings-window.ps1')
    Assert-StillbarSettingsWindow $app.MainWindowHandle $ini -TestChrome
    # This block only runs on a fresh hosted runner. Exercise the real settings control.
    $run='HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Run'
    $expected='"'+$exe+'" --background'
    [StillbarTestWindow]::Click([StillbarTestWindow]::GetDlgItem($app.MainWindowHandle,63))
    $checkbox=[StillbarTestWindow]::GetDlgItem([StillbarTestWindow]::Page($app.MainWindowHandle),13)
    if([StillbarTestWindow]::Checked($checkbox) -or $null -ne [Microsoft.Win32.Registry]::GetValue($run,'Stillbar',$null)){
        throw 'Unexpected automatic startup registration on install'
    }
    foreach($on in $true,$false,$true){
        [StillbarTestWindow]::Click($checkbox)
        $registered=[Microsoft.Win32.Registry]::GetValue($run,'Stillbar',$null)
        if([StillbarTestWindow]::Checked($checkbox) -ne $on -or ($on -and $registered -cne $expected) -or (!$on -and $null -ne $registered)){
            throw "Wrong startup state after toggle ($on)"
        }
    }
    Write-Output 'PASS: startup off by default, quoted installed path, opt-in, opt-out and re-enable'
    Start-Process -FilePath $exe -ArgumentList '--exit' -WindowStyle Hidden -Wait
    if(!$app.WaitForExit(10000)){throw 'Relaunched app did not exit'}
    Assert-StillbarFiles
    Write-Output 'PASS: waited for old process, restarted the installed app with playback disabled'
    $process=Start-Process -FilePath $uninstaller -ArgumentList "/S _?=$install" -WindowStyle Hidden -Wait -PassThru
    if($null -ne [Microsoft.Win32.Registry]::GetValue($run,'Stillbar',$null)){
        throw 'Uninstaller left its startup command behind'
    }
    if($process.ExitCode -or (Test-Path -LiteralPath $exe) -or (Test-Path -LiteralPath $uninstallKey) -or
       (Test-Path -LiteralPath $browserKey) -or (Test-Path -LiteralPath $chromeKey) -or (Get-FileHash -LiteralPath $ini).Hash -ne $iniHash -or
       !(Test-Path -LiteralPath $custom)){throw 'Uninstall test failed'}
    Write-Output 'PASS: per-user install, integration and uninstall'
}
