param(
    [Parameter(Mandatory)][version]$TargetVersion,
    [Parameter(Mandatory)][string]$OutputDirectory
)
$ErrorActionPreference='Stop'
$uninstallKey='HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\Stillbar'
if($env:GITHUB_ACTIONS -ne 'true' -or $env:RUNNER_ENVIRONMENT -ne 'github-hosted' -or
   $env:GITHUB_REPOSITORY -ne 'miqonee/Stillbar' -or (Test-Path -LiteralPath $uninstallKey) -or
   (Get-Process -Name Stillbar -ErrorAction SilentlyContinue)){
    throw 'Run only on a fresh, hosted Stillbar release runner.'
}
if($TargetVersion -le [version]'0.7.1'){throw 'Expected a release newer than the first updater.'}

# Use the public 0.7.1 client unmodified. It must discover the new release by
# itself, without an injected URL, mocked API, token or special update flag.
$root=(New-Item -ItemType Directory -Path (Join-Path $env:RUNNER_TEMP 'Stillbar update test')).FullName
$baseline=Join-Path $root 'setup-0.7.1.exe'
$install=Join-Path $root 'Stillbar'
$exe=Join-Path $install 'Stillbar.exe'
$ini=Join-Path $install 'settings.ini'
$expected=Join-Path $root 'expected'
Expand-Archive -LiteralPath (Join-Path $OutputDirectory 'Stillbar-win-x64.zip') -DestinationPath $expected
Invoke-WebRequest -Uri 'https://github.com/miqonee/Stillbar/releases/download/v0.7.1/Stillbar-Setup.exe' -OutFile $baseline -MaximumRetryCount 2
if((Get-FileHash -LiteralPath $baseline).Hash -ne 'a73ff9104c418fd28c7d717ea7e33b338ad88a8a6b238c18ff4d3f22290120fc'){
    throw 'Unexpected 0.7.1 installer'
}
$setup=Start-Process -FilePath $baseline -WindowStyle Hidden -ArgumentList "/S /D=$install" -Wait -PassThru
if($setup.ExitCode -ne 0 -or (Get-Item -LiteralPath $exe).VersionInfo.FileVersion -ne '0.7.1'){
    throw 'Cannot install the original release'
}
Set-Content -LiteralPath $ini -Value '[Appearance]','Radius=19' -Encoding ascii
$before=(Get-FileHash -LiteralPath $ini).Hash

Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class StillbarTestWindow {
    [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr parent,int id);
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr FindWindowEx(IntPtr parent,IntPtr after,string cls,string title);
    public static IntPtr Page(IntPtr parent) {
        var child = FindWindowEx(parent, IntPtr.Zero, "Stillbar.SettingsPage", null);
        if (child == IntPtr.Zero) throw new Exception("Cannot find Stillbar settings page");
        return child;
    }
    [DllImport("user32.dll")] public static extern bool IsWindowEnabled(IntPtr window);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr window);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)]
    static extern IntPtr SendMessageTimeout(IntPtr window,uint msg,IntPtr wParam,StringBuilder text,uint flags,uint timeout,out IntPtr result);
    public static string Caption(IntPtr window) {
        var text = new StringBuilder(512);
        IntPtr result;
        if (window == IntPtr.Zero || SendMessageTimeout(window,13,(IntPtr)text.Capacity,text,2,5000,out result)==IntPtr.Zero)
            throw new Exception("Cannot read Stillbar control");
        return text.ToString();
    }
    public static void Click(IntPtr button) {
        IntPtr result;
        if (!IsWindowVisible(button) || !IsWindowEnabled(button) ||
            SendMessageTimeout(button,0x00F5,IntPtr.Zero,null,2,10000,out result)==IntPtr.Zero)
            throw new Exception("Cannot click Stillbar button");
    }
}
'@
function Get-StillbarWindow([Diagnostics.Process]$Process){
    $deadline=[DateTime]::UtcNow.AddSeconds(20)
    do {
        $Process.Refresh()
        if($Process.HasExited){throw "Stillbar exited with code $($Process.ExitCode)"}
        if($Process.MainWindowHandle -ne [IntPtr]::Zero){return $Process.MainWindowHandle}
        Start-Sleep -Milliseconds 200
    }while([DateTime]::UtcNow -lt $deadline)
    throw 'No Stillbar settings window'
}
$client=[Diagnostics.Process]::Start($exe)
$window=Get-StillbarWindow $client
[StillbarTestWindow]::Click([StillbarTestWindow]::GetDlgItem($window,63))
$body=[StillbarTestWindow]::Page($window)
$button=[StillbarTestWindow]::GetDlgItem($body,85)
$hint=[StillbarTestWindow]::GetDlgItem($body,87)
$label="Обновить до $TargetVersion"
# Allow time for the public releases/latest endpoint to reflect the new tag.
$deadline=[DateTime]::UtcNow.AddSeconds(140)
while($true){
    if([StillbarTestWindow]::IsWindowEnabled($button)){
        $caption=[StillbarTestWindow]::Caption($button)
        if($caption -ceq $label){break}
        Write-Output ([StillbarTestWindow]::Caption($hint))
        if($caption -cne 'Проверить обновления'){throw "Unexpected offer $caption"}
        if([DateTime]::UtcNow -ge $deadline){throw "Timed out waiting for $label"}
        Start-Sleep -Seconds 12
        [StillbarTestWindow]::Click($button)
    }
    if([DateTime]::UtcNow -ge $deadline){throw "No update offer for $TargetVersion"}
    Start-Sleep -Milliseconds 250
}
Write-Output "PASS: public 0.7.1 offered '$label'"
[StillbarTestWindow]::Click($button)
if(!$client.WaitForExit(90000)){throw "Old process still running. $([StillbarTestWindow]::Caption($hint))"}
$deadline=[DateTime]::UtcNow.AddSeconds(40)
do{
    $new=Get-Process -Name Stillbar -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $exe -and $_.MainWindowHandle -ne [IntPtr]::Zero }
    if($new){break}
    Start-Sleep -Milliseconds 200
}while([DateTime]::UtcNow -lt $deadline)
if(!$new -or $new.Id -eq $client.Id){throw 'Failed to restart the updated application'}
$window=Get-StillbarWindow $new
$body=[StillbarTestWindow]::Page($window)
$versionText=[StillbarTestWindow]::Caption([StillbarTestWindow]::GetDlgItem($body,70))
if($versionText -cne "Stillbar $TargetVersion" -or
   (Get-ItemPropertyValue -LiteralPath $uninstallKey -Name DisplayVersion) -ne "$TargetVersion"){
    throw "Wrong version after restart. $versionText"
}
foreach($file in Get-ChildItem -LiteralPath $expected -Recurse -File){
    $target=Join-Path $install $file.FullName.Substring($expected.Length+1)
    if((Get-FileHash -LiteralPath $file.FullName).Hash -ne (Get-FileHash -LiteralPath $target).Hash){throw "Unexpected installed file $target"}
}
if((Get-FileHash -LiteralPath $ini).Hash -ne $before){throw 'User settings changed during update'}
Write-Output "PASS: one click from 0.7.1 to $versionText, new process, correct payload, settings intact"
Start-Process -FilePath $exe -ArgumentList '--exit' -WindowStyle Hidden -Wait
if(!$new.WaitForExit(10000)){throw 'Updated application did not exit'}
