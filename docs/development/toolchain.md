# Tools used to build these DLLs

Mods and the API host are written in C++20. Microsoft's MSVC compiler/linker from
Visual Studio 18 Community produces Windows x64 DLLs (installed toolset 14.51.36231).
CMake configures the project; MSBuild compiles it; CTest runs the regression checks.
Python scripts inspect installed assets, generate the road graph, verify contracts and
assemble ZIP files. Capstone is used for reviewed x64 disassembly. dumpbin inspects DLL
imports. Windows GDI+ paints the map/item browser; AnyAPI composites those canvases
through Direct3D 12, Direct3D 11-on-12 and Direct2D. These are libraries, not separate apps.

Friends do not need Visual Studio, Python or CMake to play with the runtime ZIP.
Every DLL links the Visual C++ runtime statically (`/MT`, set once in
`native/CMakeLists.txt`), so players do not need the Visual C++ Redistributable, and an
older `MSVCP140.dll` on their PC cannot break a DLL built with a newer toolset. The DLLs
only import Windows system and graphics libraries, all present on Windows 10 (64-bit) and
Windows 11. The same build runs on both; there is no separate Windows 10 build.
Check with `dumpbin /dependents`: no `MSVCP140`, `VCRUNTIME140` or `api-ms-win-crt-*` line.

Source layout: `native/` holds implementations and tests, `sdk/include/` holds
public headers, and `docs/` holds API contracts and mod guides. The local road cache
is `generated/roads.bin`. See [Building](building.md) for complete commands.
