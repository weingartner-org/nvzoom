# Freie Lupe - Einrichtung auf einem Windows-PC (einmalig).
# Lädt den freien Compiler llvm-mingw (derselbe wie auf dem Mac) nach werkzeug\toolchain.
# Aufruf in PowerShell im Projektordner:  powershell -ExecutionPolicy Bypass -File windows\einrichten.ps1
$ErrorActionPreference = 'Stop'
$wurzel = Resolve-Path (Join-Path $PSScriptRoot '..')
$ziel = Join-Path $wurzel 'werkzeug\toolchain'
$version = '20261020'
$arch = if ($env:PROCESSOR_ARCHITECTURE -eq 'ARM64') { 'aarch64' } else { 'x86_64' }
$name = "llvm-mingw-$version-ucrt-$arch"
if (Test-Path (Join-Path $ziel "$name\bin\x86_64-w64-mingw32-clang++.exe")) { Write-Output "Compiler ist schon da: $ziel\$name"; exit 0 }
New-Item -ItemType Directory -Force $ziel | Out-Null
$zip = Join-Path $env:TEMP "$name.zip"
Write-Output "Lade $name ..."
Invoke-WebRequest -UseBasicParsing -Uri "https://github.com/mstorsjo/llvm-mingw/releases/download/$version/$name.zip" -OutFile $zip
Expand-Archive -Force $zip $ziel
Remove-Item $zip
& (Join-Path $ziel "$name\bin\x86_64-w64-mingw32-clang++.exe") --version | Select-Object -First 1
Write-Output "Fertig. Bauen mit: powershell -ExecutionPolicy Bypass -File windows\bauen.ps1"
