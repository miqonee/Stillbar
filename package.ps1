param(
    [Parameter(Mandatory)][string]$BuildDirectory,
    [string]$OutputDirectory = (Join-Path $PSScriptRoot 'artifacts'),
    [string]$MakeNSIS
)
$ErrorActionPreference = 'Stop'
$source = (Resolve-Path -LiteralPath $BuildDirectory).Path
$output = [IO.Path]::GetFullPath($OutputDirectory)
if (!$MakeNSIS) {
    $MakeNSIS = @(
        (Join-Path $PSScriptRoot '.tools\nsis-3.10\Bin\makensis.exe')
        (Join-Path ${env:ProgramFiles(x86)} 'NSIS\makensis.exe')
        (Get-Command 'makensis.exe' -ErrorAction SilentlyContinue).Source
    ) | Where-Object { $_ -and (Test-Path -LiteralPath $_ -PathType Leaf) } | Select-Object -First 1
}
if (!$MakeNSIS) { throw 'Install NSIS 3.10+ or specify -MakeNSIS.' }
$MakeNSIS = (Resolve-Path -LiteralPath $MakeNSIS).Path
$archive = Join-Path $output 'Stillbar-win-x64.zip'
$setup = Join-Path $output 'Stillbar-Setup.exe'
$staging = Join-Path $output 'Stillbar'
foreach ($target in @($staging,$setup,$archive,(Join-Path $output 'SHA256SUMS.txt'))) {
    if (Test-Path -LiteralPath $target) { throw "Output exists. Choose a new -OutputDirectory for $target." }
}
$version = (Get-Item -LiteralPath (Join-Path $source 'Stillbar.exe')).VersionInfo.FileVersion
$coreVersion = (Get-Item -LiteralPath (Join-Path $source 'Stillbar.Core.dll')).VersionInfo.FileVersion
if ($version -notmatch '^[0-9]+\.[0-9]+\.[0-9]+$' -or $version -ne $coreVersion) { throw 'Application and core versions differ.' }
$extension = Join-Path $source 'browser-extension'
$manifest = Get-Content -LiteralPath (Join-Path $extension 'manifest.json') -Raw -Encoding UTF8 | ConvertFrom-Json
if ($manifest.name -cne 'Stillbar Media' -or !$manifest.key -or 'nativeMessaging' -notin $manifest.permissions) {
    throw 'Expected a Stillbar Media developer build with a stable key.'
}
$key = [Convert]::FromBase64String($manifest.key)
$sha = [Security.Cryptography.SHA256]::Create()
try { $digest = $sha.ComputeHash($key) } finally { $sha.Dispose() }
$id = -join ($digest[0..15] | ForEach-Object { [char](97+($_ -shr 4)); [char](97+($_ -band 15)) })
$allowed = [IO.File]::ReadAllText((Join-Path $PSScriptRoot 'src\browser_extension_id.hpp'))
if (!$allowed.Contains('L"' + $id + '"')) { throw 'Extension ID does not match native host registration.' }
New-Item -ItemType Directory -Path (Join-Path $staging 'browser-extension') -Force | Out-Null
foreach ($file in @('Stillbar.exe','Stillbar.Core.dll','Stillbar.BrowserHost.exe')) {
    Copy-Item -LiteralPath (Join-Path $source $file) -Destination $staging
}
foreach ($file in @('background.js','content.js','page.js','manifest.json','popup.html','popup.js','icon128.png')) {
    Copy-Item -LiteralPath (Join-Path $extension $file) -Destination (Join-Path $staging 'browser-extension')
}
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'LICENSE'),(Join-Path $PSScriptRoot 'README.md'),(Join-Path $PSScriptRoot 'README.ru.md') -Destination $staging
$icon = Join-Path $PSScriptRoot 'assets\Stillbar.ico'
$script = Join-Path $PSScriptRoot 'installer\stillbar.nsi'
& $MakeNSIS /V2 /WX /INPUTCHARSET UTF8 "/DPAYLOAD=$staging" "/DICON=$icon" "/DOUTFILE=$setup" "/DVERSION=$version" $script
if ($LASTEXITCODE -ne 0 -or !(Test-Path -LiteralPath $setup -PathType Leaf)) { throw 'Installer build failed.' }
if ((Get-Item -LiteralPath $setup).VersionInfo.FileVersion -ne $version) { throw 'Installer version mismatch.' }
Compress-Archive -Path (Join-Path $staging '*') -DestinationPath $archive
$checksums = foreach ($file in @($setup, $archive)) {
    $hash = (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash.ToLowerInvariant()
    "$hash  $([IO.Path]::GetFileName($file))"
}
[IO.File]::WriteAllLines((Join-Path $output 'SHA256SUMS.txt'), [string[]]$checksums, [Text.UTF8Encoding]::new($false))
Write-Output "INSTALLER=$setup"
Write-Output "PACKAGE=$archive"
