param([Parameter(Mandatory)][string]$Tag)
$ErrorActionPreference = 'Stop'
if ($Tag -cnotmatch '^v(0|[1-9][0-9]{0,4})\.(0|[1-9][0-9]{0,4})\.(0|[1-9][0-9]{0,4})\z') {
    throw 'Use a stable tag such as v0.7.2.'
}
$major, $minor, $patch = [int]$Matches[1], [int]$Matches[2], [int]$Matches[3]
if ([Math]::Max([Math]::Max($major, $minor), $patch) -gt 65535) {
    throw 'Each version number must fit in a Windows version resource.'
}
$version = "$major.$minor.$patch"
$src = Join-Path $PSScriptRoot '..\src'
$header = @(
    '#pragma once'
    "#define STILLBAR_VERSION_NUMBERS $major,$minor,$patch,0"
    ('#define STILLBAR_VERSION_STRING "{0}"' -f $version)
    ('#define STILLBAR_VERSION_MS 0x{0:X4}{1:X4}' -f $major, $minor)
    ('#define STILLBAR_VERSION_LS 0x{0:X4}0000' -f $patch)
)
$manifestPath = Join-Path $src 'app.manifest'
$manifest = [IO.File]::ReadAllText($manifestPath)
$pattern = '<assemblyIdentity version="[0-9.]+?"'
if ($manifest -notmatch $pattern) { throw 'Assembly version not found.' }
$manifest = $manifest -replace $pattern, ('<assemblyIdentity version="{0}.0"' -f $version)
$utf8 = [Text.UTF8Encoding]::new($false)
[IO.File]::WriteAllLines((Join-Path $src 'version.hpp'), $header, $utf8)
[IO.File]::WriteAllText($manifestPath, $manifest, $utf8)
Write-Output "Stillbar $version"
