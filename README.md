# NVZoom

A free screen magnifier for the NVDA screen reader: sharp magnification on the graphics card, colour filters, split screen, read along with word highlighting and reading tools.

Needs NVDA 2026.2 or newer.

## User guide

- English: [addon/doc/en/readme.md](addon/doc/en/readme.md)
- Deutsch: [addon/doc/de/readme.md](addon/doc/de/readme.md)

## Report a problem

NVDA menu, Tools, "NVZoom: Report a problem". Data is sent to openlearnspace.org only when you press Send.

## Build

- `addon/`: the NVDA add-on (Python)
- `engine/`: the magnifier engine (C++, Direct3D 11), built as `lupenmaschine.dll`

On Windows (PowerShell), once `windows\\einrichten.ps1` to fetch the llvm-mingw compiler, then `windows\\bauen.ps1`. The package is written to `build\\`.

Source comments are written in German.

## Licence

GNU General Public License, version 2 or later. See `LICENSE`.

Author: Johannes Weingartner
