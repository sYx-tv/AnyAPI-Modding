# Anymaker Vehicle Builder

A standalone Windows app (Electron) for building Anymaker creations outside the game, in the spirit of a
workshop vehicle editor. Source: `vehiclebuilder/`.

## What it does
- Reads the part list (`rom/data/vehicle_component_definitions.json`), part models (`rom/meshes`) and the
  paint palette straight from the user's game install. Modded parts come from the JSON files mods write to
  `<game>/AnyAPI and Modding/<Mod>/`. No game data is shipped with the app.
- Opens and saves real creation files (`.data` + `.meta`) in `%APPDATA%\Anymaker\creations`, with backups in
  `creations/.vehicle-builder-backups` and an overwrite prompt.
- Tools: select/move/turn, place parts (ghost preview, stretch length), struts (line, rectangle, box),
  plates (plate, window, hatch, opening), connections (mechanical, electric, data, liquid, gas, belt) with
  A* auto-routing into square bends, paint (whole part or one paint slot), mirror mode, copy/paste,
  undo/redo, a microcontroller code editor and live part checks.

## Status
| Item | State |
| --- | --- |
| Round trip of existing saves (parts, links, struts, plates kept) | proven on 11 saves |
| Part cells / overlap from definition zones | proven against those saves |
| Saved creations load in game | likely (same format, not yet tested in game) |
| Default MC name of an unnamed part = name with non-letters as `_` | likely (from saves) |
| `bool` / `string` MC variable value types | unproven |
| Tyre models on wheels, editing parts on angled plates | not done |

## Develop
```
cd vehiclebuilder
npm install
npm start                       # Electron
ANYMAKER_DIR=<game> node tools/devserver.mjs   # browser at http://localhost:5177
node tools/selftest.mjs <rom dir> <saves...>    # round trip + checks
tools/package-win.sh <electron-win32-x64.zip> dist   # portable Windows zip
```
