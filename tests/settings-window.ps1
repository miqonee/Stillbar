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

function Assert-StillbarSettingsWindow([IntPtr]$Window,[string]$Ini){
    if($env:GITHUB_ACTIONS -ne 'true' -or $env:RUNNER_ENVIRONMENT -ne 'github-hosted'){
        throw 'Clipboard checks run only on a fresh, hosted runner.'
    }
    $page=[StillbarTestWindow]::Page($Window)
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
