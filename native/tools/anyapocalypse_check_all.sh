#!/usr/bin/env bash
# Every AnyApocalypse check in one go (Linux, needs g++ and g++-mingw-w64-x86-64-posix):
#   1. the logic, steam, water, threat, drill and custom zombie unit tests, 2. the balance check (tools/anyapocalypse_check.py),
#   3. the cloud cross-compile of the bundle (AnyCareer + AnyApocalypse) and its export table.
# Usage: native/tools/anyapocalypse_check_all.sh [output dir]   (the DLL lands there, default /tmp/apoc)
set -euo pipefail
here="$(cd "$(dirname "$0")/.." && pwd)"; root="$here/.."; out="${1:-/tmp/apoc}"
mkdir -p "$out"
echo "== logic tests"
g++ -std=c++20 -O1 -Wall -Wno-unused -I "$here" "$here/tests/anyapocalypse_logic_test.cpp" -o "$out/apoc_test"
"$out/apoc_test"
g++ -std=c++20 -O1 -Wall -Wno-unused -I "$here" "$here/tests/anyapocalypse_steam_test.cpp" -o "$out/apoc_steam_test"
"$out/apoc_steam_test"
g++ -std=c++20 -O1 -Wall -Wno-unused -I "$here" "$here/tests/anyapocalypse_water_test.cpp" -o "$out/apoc_water_test"
g++ -std=c++20 -O1 -Wall -Wno-unused -I "$here" "$here/tests/anyapocalypse_threat_test.cpp" -o "$out/apoc_threat_test"
"$out/apoc_threat_test"
"$out/apoc_water_test"
g++ -std=c++20 -O1 -Wall -Wno-unused -I "$here" "$here/tests/anyapocalypse_drill_test.cpp" -o "$out/apoc_drill_test"
g++ -std=c++20 -O1 -Wall -Wno-unused -I "$here" "$here/tests/anyapocalypse_customz_test.cpp" -o "$out/apoc_customz_test"
"$out/apoc_customz_test"
"$out/apoc_drill_test"
echo "== balance"
python3 "$here/tools/anyapocalypse_check.py"
echo "== cross-compile"
cxx="x86_64-w64-mingw32-g++ -std=c++20 -O2 -Wall -Wno-unused -I $root/sdk/include -I $root/sdk/experimental/include -I $here"
pids=()
for p in part_anycareer part_anyapocalypse anyapocalypse_bundle; do rm -f "$out/$p.o"; $cxx -c "$here/bundles/$p.cpp" -o "$out/$p.o" & pids+=($!); done
for pid in "${pids[@]}"; do wait "$pid" || { echo "compile failed"; exit 1; }; done
x86_64-w64-mingw32-g++ -shared -static -static-libgcc -static-libstdc++ "$out"/part_anycareer.o "$out"/part_anyapocalypse.o "$out"/anyapocalypse_bundle.o -o "$out/AnyApocalypse.dll"
x86_64-w64-mingw32-strip "$out/AnyApocalypse.dll"
exports="$(x86_64-w64-mingw32-objdump -p "$out/AnyApocalypse.dll")"
for e in AnyAPI_BundleParts anycareer_ModInit anyapocalypse_ModInit anyapocalypse_ModReady; do
  grep -q " $e\$" <<<"$exports" || { echo "missing export $e"; exit 1; }
done
bad="$(grep "DLL Name" <<<"$exports" | grep -viE "kernel32|msvcrt|user32" || true)"
[ -z "$bad" ] || { echo "unexpected imports: $bad"; exit 1; }
echo "AnyApocalypse.dll: $(stat -c %s "$out/AnyApocalypse.dll") bytes, exports and imports ok"
echo "all checks ok"
