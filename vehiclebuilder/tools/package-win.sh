#!/bin/sh
# Builds a portable Windows zip: tools/package-win.sh <electron-win32-x64.zip> <out-dir>
set -e
EZIP="$1"; OUT="${2:-dist}"
HERE="$(cd "$(dirname "$0")/.." && pwd)"
VER=$(node -p "require('$HERE/package.json').version")
NAME="AnymakerVehicleBuilder"
STAGE="$OUT/$NAME"
rm -rf "$STAGE" && mkdir -p "$STAGE"
unzip -q "$EZIP" -d "$STAGE"
mv "$STAGE/electron.exe" "$STAGE/Anymaker Vehicle Builder.exe"
rm -f "$STAGE/resources/default_app.asar"
find "$STAGE/locales" -type f ! -name "en-US.pak" -delete
APP="$STAGE/resources/app"
mkdir -p "$APP"
cp -r "$HERE/main.cjs" "$HERE/preload.cjs" "$HERE/backend.cjs" "$HERE/src" "$APP/"
node -e "const p=require('$HERE/package.json');delete p.devDependencies;delete p.dependencies;p.scripts={};require('fs').writeFileSync('$APP/package.json',JSON.stringify(p,null,2))"
(cd "$OUT" && rm -f "$NAME-$VER.zip" && zip -qr "$NAME-$VER.zip" "$NAME")
echo "$OUT/$NAME-$VER.zip"
