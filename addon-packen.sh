#!/bin/bash
# Packt die Freie Lupe als NVDA-Add-on. Die Quelle bleibt sauber, gebaut wird in build/addon/.
set -euo pipefail
cd "$(dirname "$0")"

DLL="build/lupenmaschine.dll"
BAU="build/addon"
ZIEL="nvZoom-$(sed -n 's/^version = "\(.*\)"/\1/p' addon/manifest.ini).nvda-addon"  # Version aus dem Manifest (die EINE Stelle)

if [ ! -f "$DLL" ]; then
	echo "Fehler: $DLL fehlt. Erst die Maschine bauen." >&2
	exit 1
fi

rm -rf "$BAU"
mkdir -p "$BAU"
cp -R addon/. "$BAU/"
find "$BAU" -name "__pycache__" -type d -prune -exec rm -rf {} +
find "$BAU" -name ".DS_Store" -delete
mkdir -p "$BAU/globalPlugins/nvZoom/lib"
cp "$DLL" "$BAU/globalPlugins/nvZoom/lib/lupenmaschine.dll"
cp build/nvzoom-kamera.exe "$BAU/globalPlugins/nvZoom/lib/"

rm -f "build/$ZIEL"
(cd "$BAU" && zip -r -X -q "../$ZIEL" .)
echo "Fertig: build/$ZIEL"
