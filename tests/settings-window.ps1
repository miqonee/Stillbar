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
    [DllImport("user32.dll", EntryPoint="SendMessageTimeoutW", ExactSpelling=true)]
    static extern IntPtr SendControl(IntPtr window,uint msg,IntPtr wParam,IntPtr lParam,uint flags,uint timeout,out IntPtr result);
    static int Control(IntPtr window, uint msg, int value, IntPtr data) {
        IntPtr result;
        if (window == IntPtr.Zero || SendControl(window,msg,(IntPtr)value,data,2,5000,out result) == IntPtr.Zero)
            throw new Exception("Cannot query Stillbar option");
        return result.ToInt32();
    }
    public static void VerifyOptions(IntPtr page, int id, int count) {
        var field = GetDlgItem(page, id);
        if (!IsWindowVisible(field) || Control(field,0x0146,0,IntPtr.Zero) != count)
            throw new Exception("Unexpected options for " + id);
    }
    public static bool Checked(IntPtr checkbox) {
        return Control(checkbox,0x00F0,0,IntPtr.Zero)==1;
    }
    public static void ChooseBrowser(IntPtr page, int index) {
        var field = GetDlgItem(page, 97);
        if (Control(field,0x014E,index,IntPtr.Zero) != index) throw new Exception("Cannot change selected browser");
        Control(page,0x0111,97 | (1 << 16),field);
    }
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

function Assert-StillbarSettingsWindow([IntPtr]$Window,[string]$Ini,[switch]$TestChrome){
    if($env:GITHUB_ACTIONS -ne 'true' -or $env:RUNNER_ENVIRONMENT -ne 'github-hosted'){
        throw 'Clipboard checks run only on a fresh, hosted runner.'
    }
    $page=[StillbarTestWindow]::Page($Window)
    [StillbarTestWindow]::Click([StillbarTestWindow]::GetDlgItem($Window,60))
    [StillbarTestWindow]::VerifyOptions($page,15,3)
    [StillbarTestWindow]::VerifyOptions($page,94,4)
    if(![StillbarTestWindow]::IsWindowVisible([StillbarTestWindow]::GetDlgItem($page,93))){
        throw 'Missing minimal clock option'
    }
    $labels=@{400='19 DIP';402='29%';407='57%';408='58%';412='58%';415='672 DIP'}
    foreach($id in $labels.Keys){
        $value=[StillbarTestWindow]::Caption([StillbarTestWindow]::GetDlgItem($page,$id))
        if($value -cne $labels[$id]){throw "Wrong setting after restart in $id ($value)"}
    }
    function Assert-StillbarCopy([int]$Id,[string]$Expected){
        $button=[StillbarTestWindow]::GetDlgItem($page,$Id)
        if([StillbarTestWindow]::Caption($button) -cne $Expected){throw "Wrong path in field $Id"}
        [StillbarTestWindow]::Click($button)
        if((Get-Clipboard -Raw) -cne $Expected){throw "Clipboard mismatch in field $Id"}
    }
    [StillbarTestWindow]::Click([StillbarTestWindow]::GetDlgItem($Window,63))
    Assert-StillbarCopy 90 $Ini
    [StillbarTestWindow]::Click([StillbarTestWindow]::GetDlgItem($Window,64))
    Assert-StillbarCopy 89 'browser://extensions'
    Assert-StillbarCopy 83 (Join-Path $env:LOCALAPPDATA 'Stillbar\Browser\Extension')
    [StillbarTestWindow]::VerifyOptions($page,97,2)
    [StillbarTestWindow]::ChooseBrowser($page,1)
    Assert-StillbarCopy 89 'chrome://extensions'
    $chromeKey='HKCU:\Software\Google\Chrome\NativeMessagingHosts\org.stillbar.media'
    if(Test-Path -LiteralPath $chromeKey){
        throw 'Viewing Chrome instructions must not enable native messaging'
    }
    if($TestChrome){
        [StillbarTestWindow]::Click([StillbarTestWindow]::GetDlgItem($page,75))
        $folder=Join-Path $env:LOCALAPPDATA 'Stillbar\Browser\Chrome\Extension'
        Assert-StillbarCopy 83 $folder
        $manifest=(Get-Item -LiteralPath $chromeKey).GetValue('')
        $native=Get-Content -LiteralPath $manifest -Raw -Encoding utf8 | ConvertFrom-Json
        if(!(Test-Path -LiteralPath $native.path) -or (Split-Path $native.path -Leaf) -ne 'Stillbar.ChromeHost.exe'){
            throw 'Missing Chrome native host'
        }
        [StillbarTestWindow]::Click([StillbarTestWindow]::GetDlgItem($page,77))
        if((Test-Path -LiteralPath $chromeKey) -or !(Test-Path 'HKCU:\Software\Chromium\NativeMessagingHosts\org.stillbar.media')){
            throw 'Chrome opt-out must preserve Yandex registration'
        }
        Write-Output 'PASS: separate Chrome opt-in, copied folder, native host and opt-out'
    }
    [StillbarTestWindow]::ChooseBrowser($page,0)
    Assert-StillbarCopy 89 'browser://extensions'
    foreach($id in 65,66,67){
        [StillbarTestWindow]::Click([StillbarTestWindow]::GetDlgItem($Window,$id))
        if(![StillbarTestWindow]::IsWindowVisible([StillbarTestWindow]::GetDlgItem($page,490))){
            throw "Missing taskbar preview on page $id"
        }
        if($id -eq 65 -and ![StillbarTestWindow]::IsWindowVisible([StillbarTestWindow]::GetDlgItem($page,600))){
            throw 'Missing auto-hide mode selector'
        }
    }
    Write-Output 'PASS: auto-hide, effects and profiles pages after upgrade'
    Write-Output 'PASS: original slider values and click-to-copy for settings, extensions URL and expanded folder'
}
