# Freie Lupe - bauen auf Windows (dasselbe wie probe/bauen.sh auf dem Mac).
# Ergebnis in probe\build: lupenmaschine.dll, lupenprobe.exe, tasten.exe, vergleich.exe und das Add-on.
$ErrorActionPreference = 'Stop'
$probe = Resolve-Path (Join-Path $PSScriptRoot '..')
# Toolchain-Ordner: werkzeug\toolchain (nicht in git). In einem git worktree fehlt er - dann FREIELUPE_TOOLCHAIN auf den Ordner im Hauptcheckout setzen.
$tcOrdner = if ($env:FREIELUPE_TOOLCHAIN) { $env:FREIELUPE_TOOLCHAIN } else { Join-Path $probe 'werkzeug\toolchain' }
$tc = Get-ChildItem $tcOrdner -Directory -Filter 'llvm-mingw-*' -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $tc) { throw 'Compiler fehlt - zuerst windows\einrichten.ps1 ausführen.' }
$cxx = Join-Path $tc.FullName 'bin\x86_64-w64-mingw32-clang++.exe'
$b = Join-Path $probe 'build'; New-Item -ItemType Directory -Force $b | Out-Null
Push-Location $probe
try {
	& $cxx -std=c++20 -O2 -Wall -Wno-missing-field-initializers -shared -static -o build\lupenmaschine.dll engine\lupenmaschine.cpp `
		-ld3d11 -ldxgi -ld3dcompiler -ld2d1 -ldwrite -luser32 -lgdi32 -lshell32 "-Wl,--out-implib,build\liblupenmaschine.dll.a"
	if ($LASTEXITCODE) { throw 'DLL baut nicht' }
	& $cxx -std=c++20 -O2 -Wall -static -municode -o build\lupenprobe.exe engine\lupenprobe.cpp build\liblupenmaschine.dll.a -luser32 -lgdi32
	if ($LASTEXITCODE) { throw 'lupenprobe.exe baut nicht' }
	& $cxx -O2 -static -municode -o build\tasten.exe versuche\tasten.cpp -luser32
	& $cxx -O2 -static -municode -o build\vergleich.exe versuche\vergleich.cpp build\liblupenmaschine.dll.a -luser32 -lgdi32
	# Schrift-Prüfstand (Dirigent A1): Quelle/Wahrheit für werkzeug\schrift-pruefstand.py
	& $cxx -std=c++20 -O2 -Wall -static -municode -o build\schriftquelle.exe engine\schriftquelle.cpp -ldwrite -lgdi32 -luser32
	if ($LASTEXITCODE) { throw 'schriftquelle.exe baut nicht' }
	# Kamerafenster (27.12.2026): eigenes kleines Programm im Add-on
	& $cxx -std=c++20 -O2 -Wall -Wno-missing-field-initializers -static -municode -mwindows -o build\nvzoom-kamera.exe engine\kamera.cpp `
		-ld3d11 -ldxgi -ld3dcompiler -lmfplat -lmf -lmfreadwrite -lmfuuid -lole32 -loleaut32 -luser32 -lgdi32 -lshell32 -lwindowscodecs -luuid
	if ($LASTEXITCODE) { throw 'nvzoom-kamera.exe baut nicht' }
	# Add-on packen (wie addon-packen.sh)
	$bau = Join-Path $b 'addon'
	if (Test-Path $bau) { Remove-Item -Recurse -Force $bau }
	Copy-Item -Recurse addon $bau
	Get-ChildItem $bau -Recurse -Directory -Filter '__pycache__' | Remove-Item -Recurse -Force
	New-Item -ItemType Directory -Force "$bau\globalPlugins\nvZoom\lib" | Out-Null
	Copy-Item build\lupenmaschine.dll, build\nvzoom-kamera.exe "$bau\globalPlugins\nvZoom\lib\"
	# Vorübersetzte Shader ins Paket (nur lesen; schnelleres erstes Bild, auch auf dem Anmeldebildschirm, wo nichts geschrieben werden darf).
	# Ohne Fenster und ohne Grafikkarte; die Schlüssel enthalten keine Übersetzer-Kennung, die Dateien gelten also auf jedem Rechner.
	& build\lupenprobe.exe --shader-paket "$bau\globalPlugins\nvZoom\lib\shader"
	if ($LASTEXITCODE) { throw 'Shader-Paket wird nicht erzeugt' }
	# Versionsnummer steht an EINER Stelle: addon\manifest.ini (version = "x.y.z"); Paketname folgt ihr
	$version = (Get-Content addon\manifest.ini | Select-String '^version\s*=\s*"(.+)"').Matches[0].Groups[1].Value
	if (-not $version) { throw 'Versionsnummer fehlt in addon\manifest.ini' }
	Get-ChildItem build\nvZoom-*.nvda-addon -ErrorAction SilentlyContinue | Remove-Item   # alte Pakete weg: in build liegt immer genau eins
	$zip = Join-Path $b "nvZoom-$version.zip"; $addon = Join-Path $b "nvZoom-$version.nvda-addon"
	Remove-Item $zip, $addon -ErrorAction SilentlyContinue
	# Nicht Compress-Archive: PowerShell 5.1 schreibt "\" in die Pfade, Zip verlangt "/".
	Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
	$archiv = [System.IO.Compression.ZipFile]::Open($zip, 'Create')
	try {
		Get-ChildItem $bau -Recurse -File | ForEach-Object {
			$name = $_.FullName.Substring($bau.Length + 1).Replace('\', '/')
			[void][System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archiv, $_.FullName, $name, 'Optimal')
		}
	} finally { $archiv.Dispose() }
	Move-Item $zip $addon
	Get-ChildItem build\*.dll, build\*.exe, build\*.nvda-addon | Select-Object Name, Length | Format-Table -AutoSize
} finally { Pop-Location }
