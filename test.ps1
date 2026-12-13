param(
    [string]$OutputDirectory=(Join-Path $PSScriptRoot 'artifacts'),
    [switch]$SkipRegistry,
    [switch]$Handoff,
    [switch]$Live
)
$ErrorActionPreference='Stop'
$artifacts=(Resolve-Path -LiteralPath $OutputDirectory).Path
$package=Join-Path $artifacts 'Stillbar'
$setup=Get-Item -LiteralPath (Join-Path $artifacts 'Stillbar-Setup.exe')
$zipPath=Join-Path $artifacts 'Stillbar-win-x64.zip'
$version=$setup.VersionInfo.FileVersion
foreach($name in @('Stillbar.exe','Stillbar.Core.dll')) {
    if((Get-Item -LiteralPath (Join-Path $package $name)).VersionInfo.FileVersion -ne $version){throw "Version mismatch in $name"}
}
$checksums=Get-Content -LiteralPath (Join-Path $artifacts 'SHA256SUMS.txt')
foreach($asset in @($setup.FullName,$zipPath)){
    $hash=(Get-FileHash -LiteralPath $asset).Hash.ToLowerInvariant()
    if("$hash  $([IO.Path]::GetFileName($asset))" -cnotin $checksums){throw "SHA-256 mismatch on $asset"}
}
$zip=[IO.Compression.ZipFile]::OpenRead($zipPath)
try {
    $expected=@('Stillbar.exe','Stillbar.Core.dll','Stillbar.BrowserHost.exe','LICENSE','README.md','README.ru.md')
    $expected+=@('background.js','content.js','page.js','manifest.json','popup.html','popup.js','icon128.png') | ForEach-Object {"browser-extension/$_"}
    if(Compare-Object $expected @($zip.Entries | ForEach-Object {$_.FullName.Replace('\','/')})){throw 'Unexpected ZIP contents'}
    foreach($entry in $zip.Entries){
        $stream=$entry.Open()
        try{
            if((Get-FileHash -InputStream $stream).Hash -ne (Get-FileHash -LiteralPath (Join-Path $package $entry.FullName)).Hash){throw "Corrupt ZIP entry $entry"}
        }finally{$stream.Dispose()}
    }
}finally{$zip.Dispose()}
Write-Output "PASS: both $version assets, checksums and every ZIP file"
if(!(Get-Command cl.exe -ErrorAction SilentlyContinue)){
    $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $vs=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    & (Join-Path $vs 'Common7\Tools\Launch-VsDevShell.ps1') -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
}
$tests=Join-Path $PSScriptRoot ('build\tests-'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $tests | Out-Null
Push-Location $tests
try {
    $flags=@('/nologo','/std:c++20','/EHsc','/W4','/WX','/MT','/utf-8','/DUNICODE','/D_UNICODE','/D_WIN32_WINNT=0x0A00','/DWINVER=0x0A00',"/I$PSScriptRoot\src")
    & node --test "$PSScriptRoot\tests\browser_focus.test.cjs" "$PSScriptRoot\tests\browser_media.test.cjs"
    if($LASTEXITCODE){throw 'Browser media tests failed'}
    foreach($suite in @('behavior_tests','settings_tests','device_tests','media_tests','source_window_tests','autostart_tests')){
        & cl.exe @flags "$PSScriptRoot\tests\$suite.cpp" "/Fe:$suite.exe" /link user32.lib gdi32.lib advapi32.lib ole32.lib setupapi.lib hid.lib windowsapp.lib shell32.lib propsys.lib
        if($LASTEXITCODE){throw "$suite compilation failed"}
        $suiteArgs=@(if($suite -eq 'autostart_tests' -and !$SkipRegistry){'--registry'})
        & ".\$suite.exe" @suiteArgs
        if($LASTEXITCODE){throw "$suite failed"}
    }
    & cl.exe @flags "$PSScriptRoot\tests\settings.cpp" /Fe:settings-test.exe /link advapi32.lib
    if($LASTEXITCODE){throw 'Settings test compilation failed'}
    & .\settings-test.exe $tests
    if($LASTEXITCODE){throw 'Settings test failed'}
    & cl.exe @flags "$PSScriptRoot\tests\updates.cpp" /Fo:updater-tests.obj /c
    if($LASTEXITCODE -ne 0){throw 'Failed to build updater tests'}
    & cl.exe @flags "$PSScriptRoot\src\updates.cpp" updater-tests.obj /Fe:updates-test.exe /link windowsapp.lib winhttp.lib bcrypt.lib version.lib
    if($LASTEXITCODE -ne 0){throw 'Failed to build updater tests'}
    $hash=(Get-FileHash -LiteralPath $setup.FullName).Hash.ToLowerInvariant()
    & .\updates-test.exe $setup.FullName "v$version" $hash
    if($LASTEXITCODE -ne 0){throw 'Updater tests failed'}
    if($Live){
        & .\updates-test.exe --live
        if($LASTEXITCODE -ne 0){throw 'Live GitHub Releases check failed'}
    }
    if(!$SkipRegistry){
        & cl.exe @flags "$PSScriptRoot\tests\browser_setup.cpp" /Fe:browser-test.exe /link advapi32.lib shell32.lib user32.lib
        if($LASTEXITCODE -ne 0){throw 'Failed to build integration tests'}
        & .\browser-test.exe $package (Join-Path $tests 'test browser')
        if($LASTEXITCODE -ne 0){throw "Integration tests failed ($LASTEXITCODE)"}
    }
    if($Handoff){
        # Exercise the production download-to-setup handoff with an older
        # version resource and a stand-in for the player, in a private folder.
        Copy-Item -LiteralPath "$PSScriptRoot\src\updates.cpp" -Destination $tests
        Set-Content -LiteralPath .\version.hpp -Encoding ascii -Value @(
            '#define STILLBAR_VERSION_NUMBERS 0,0,0,0'
            '#define STILLBAR_VERSION_STRING "0.0.0"'
        )
        & cl.exe @flags "$PSScriptRoot\tests\handoff.cpp" .\updates.cpp "$PSScriptRoot\build\app.res" /Fe:client.exe /link /SUBSYSTEM:WINDOWS /ENTRY:wmainCRTStartup windowsapp.lib winhttp.lib bcrypt.lib version.lib
        if($LASTEXITCODE -ne 0){throw 'Failed to build handoff test'}
        $payload=Join-Path $tests 'payload'
        Copy-Item -LiteralPath $package -Destination $payload -Recurse
        Copy-Item -LiteralPath .\client.exe -Destination "$payload\Stillbar.exe" -Force
        $target=Join-Path $tests 'portable тест'
        New-Item -ItemType Directory -Path $target | Out-Null
        Copy-Item -LiteralPath .\client.exe -Destination "$target\Stillbar.exe"
        Set-Content -LiteralPath "$target\portable-test.ini" -Value 'test'
        Set-Content -LiteralPath "$target\settings.ini" -Value 'keep'
        $bundle=Join-Path $tests 'handoff'
        & "$PSScriptRoot\package.ps1" -BuildDirectory $payload -OutputDirectory $bundle
        $packagePath=Join-Path $bundle 'Stillbar-Setup.exe'
        $digest=(Get-FileHash -LiteralPath $packagePath).Hash.ToLowerInvariant()
        $options='"'+$packagePath+'" v'+$version+' '+$digest+' "'+$target+'"'
        $client=Start-Process -FilePath "$target\Stillbar.exe" -ArgumentList $options -WindowStyle Hidden -PassThru
        if(!$client.WaitForExit(15000) -or $client.ExitCode -ne 0){throw "Setup launch failed ($($client.ExitCode))"}
        $deadline=[DateTime]::UtcNow.AddSeconds(30)
        while(!(Test-Path -LiteralPath "$target\restarted.txt") -and [DateTime]::UtcNow -lt $deadline){
            Start-Sleep -Milliseconds 200
        }
        if((Get-Content -LiteralPath "$target\restarted.txt") -ne 'active' -or
           (Get-Content -LiteralPath "$target\settings.ini") -ne 'keep' -or
           (Get-FileHash -LiteralPath "$target\Stillbar.Core.dll").Hash -ne (Get-FileHash -LiteralPath "$package\Stillbar.Core.dll").Hash){
            throw 'Installer handoff failed'
        }
        Write-Output 'PASS: version mismatch rejected, verified installer launched, previous process exited, active state passed on restart'
    }
}finally{Pop-Location}
