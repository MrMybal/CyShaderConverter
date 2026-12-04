# Dot-source on Windows before invoking CMake/Ninja. No machine settings change.
$ErrorActionPreference = 'Stop'
# Stable /showIncludes spelling/encoding for Ninja's dependency scanner.
$env:VSLANG = '1033'
$vsRoot = 'C:\Program Files\Microsoft Visual Studio\2022\Community'
if (-not $env:VCToolsInstallDir) {
    $vcVersion = (Get-Content "$vsRoot\VC\Auxiliary\Build\Microsoft.VCToolsVersion.default.txt" -Raw).Trim()
    $vcTools = "$vsRoot\VC\Tools\MSVC\$vcVersion"
    $kits = 'C:\Program Files (x86)\Windows Kits\10'
    $kitVersion = (Get-ChildItem "$kits\Include" -Directory | Sort-Object Name -Descending | Select-Object -First 1).Name
    $env:INCLUDE = "$vcTools\include;$kits\Include\$kitVersion\ucrt;$kits\Include\$kitVersion\shared;$kits\Include\$kitVersion\um;$kits\Include\$kitVersion\winrt"
    $env:LIB = "$vcTools\lib\x64;$kits\Lib\$kitVersion\ucrt\x64;$kits\Lib\$kitVersion\um\x64"
    $env:PATH = "$vcTools\bin\Hostx64\x64;$kits\bin\$kitVersion\x64;$env:PATH"
    $env:VCToolsInstallDir = "$vcTools\"
}
$cmakeTools = Join-Path $vsRoot 'Common7\IDE\CommonExtensions\Microsoft\CMake'
$env:PATH = "$vsRoot\VC\Tools\Llvm\x64\bin;$cmakeTools\CMake\bin;$cmakeTools\Ninja;$env:PATH"
