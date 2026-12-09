// AnyModelLab: turns Blender exports into test parts, so an artist can see a model in game without writing code.
//
// Every .glb (or .obj + .mtl) in "AnyAPI and Modding/AnyModelLab" becomes a part named after the file, plus the
// models baked into this DLL from native/models/anymodellab (the sample firebox). A file in the folder with the same
// name as a baked one replaces it. Each model is converted by part_model.h; the result is written beside it as
// <name>.report.txt (size, cells, paint slots, ports, warnings) and in anymaker_modding.log.
//
// How: the parts are new vehicle component definitions of the stock compass sensor's class with our own meshes, the
// AnyLaser / GpsPart route: meshes are written to rom/meshes/components (header copied from the stock
// compass_sensor_a.mesh at run time, so no game file ships with the mod), definitions to
// "AnyAPI and Modding/AnyModelLab/anymodellab_parts.json", added right after the game adds its own. When a model
// file changes, the next world load converts it again (whether the game reloads a mesh it has drawn before in the
// same session is unproven; restart the game if the old look stays).
//
// Part ids are anymodellab_<file name>: renaming a file loses the placed parts in saves. Every player needs the
// same model files. Test tool, not for the catalog.
//
// Existing part meshes: every part mesh is exported to AnyModelLab/export/<mesh>.glb, and an edited copy in
// AnyModelLab/replace/<mesh>.glb replaces it at the next world load (see export_part_meshes / apply_replacements).
//
// Zombies (zombie_model.h): on start every stock zombie look is exported from the player's own install to
// AnyModelLab/zombies/stock/<look>.glb. An edited copy saved as AnyModelLab/zombies/<look>_<anything>.glb (for example
// zombie_c_helmet.glb) becomes a new zombie kind: the edited body with the stock look's skeleton and poses, weights
// copied from the nearest stock vertex, written to rom/animations/anymodellab/. Its stats come from
// <name>.txt beside it (written with defaults the first time). Added beside the stock kinds through
// zombie_definition_container._add_definitions (AnyApocalypse's route), so it spawns naturally.
//
// EXPERIMENTAL. Hooks the part-definition loader through the experimental SDK (anymodellab_bindings.h): Anymaker
// 0.2.0 / Steam build 26328453 only.
#define NOMINMAX
#include <windows.h>
#include "anyapi_services_v1.h"
#include "anyapi_experimental.hpp"
#include "anymodellab_bindings.h"
#include "route_cell.h"
#include "anymodellab_logic.h"
#include "zombie_model.h"
#include "vehicle_reads.h"
#include "anymodellab_embedded.h"
#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace anymodellab {
namespace {
constexpr const char* kModId = "anymodellab";
constexpr const char* kStockMesh = "compass_sensor_a.mesh";
constexpr int32_t kStoreSystem = 1;              // file.e_store.system (GpsPart)

AnyModHostV1 host;
std::atomic<bool> g_ready{false}, g_stop{false};

void log(int level, const char* fmt, ...) {
    if (!host.log) return;
    char buf[1024];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    host.log(uint32_t(level), kModId, buf);
}

std::string utf8(const std::wstring& w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string s(size_t(n > 0 ? n - 1 : 0), '\0');
    if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, s.data(), n, nullptr, nullptr);
    return s;
}
std::wstring wide(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(size_t(n > 0 ? n - 1 : 0), L'\0');
    if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), n);
    return w;
}
std::string read_file(const std::wstring& path, size_t cap = kMaxFileBytes) {
    std::string data;
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return data;
    LARGE_INTEGER size{};
    if (GetFileSizeEx(h, &size) && size.QuadPart > 0 && size_t(size.QuadPart) <= cap) {
        data.resize(size_t(size.QuadPart));
        DWORD got = 0;
        if (!ReadFile(h, data.data(), DWORD(data.size()), &got, nullptr) || got != data.size()) data.clear();
    }
    CloseHandle(h);
    return data;
}
bool write_file(const std::wstring& path, const void* data, size_t size) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    bool ok = WriteFile(h, data, DWORD(size), &written, nullptr) && written == size;
    CloseHandle(h);
    return ok;
}

std::wstring g_game_dir, g_lab_dir;
std::string g_json_path;                        // UTF-8, for the game's file.path
std::string g_first_id;                         // to tell whether our parts are in a container already
std::string g_signature;                        // names, sizes and times of the model files at the last build
std::mutex g_build_mutex;                       // server and client scenes both add definitions

bool find_dirs() {
    HMODULE self = nullptr;
    wchar_t dll[MAX_PATH]{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&find_dirs, &self) ||
        !GetModuleFileNameW(self, dll, MAX_PATH)) return false;
    std::wstring dir(dll);
    dir = dir.substr(0, dir.find_last_of(L"\\/"));      // ...\AnyAPI and Modding\mods
    dir = dir.substr(0, dir.find_last_of(L"\\/"));      // ...\AnyAPI and Modding
    g_game_dir = dir.substr(0, dir.find_last_of(L"\\/"));
    g_lab_dir = dir + L"\\AnyModelLab";
    CreateDirectoryW(g_lab_dir.c_str(), nullptr);
    std::wstring readme = g_lab_dir + L"\\README.txt";
    if (GetFileAttributesW(readme.c_str()) == INVALID_FILE_ATTRIBUTES) {
        const char text[] =
            "AnyModelLab: drop Blender exports here (.glb, or .obj with its .mtl) and load a world.\r\n"
            "Each file becomes a part with the file's name (Miscellaneous category). Its report is written beside it as\r\n"
            "<name>.report.txt. Guide: docs/development/part-models.md in the AnyAPI-Modding repo.\r\n";
        write_file(readme, text, sizeof text - 1);
    }
    return true;
}

struct Source { std::string file; std::string bytes; bool baked = false; };

// Folder models (and their .mtl files), then baked ones whose name no folder model takes.
std::vector<Source> gather(std::string& signature) {
    std::vector<Source> out;
    std::map<std::string, bool> taken;
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW((g_lab_dir + L"\\*").c_str(), &fd);
    if (f != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            std::string name = utf8(fd.cFileName), low = partmodel::lower(name);
            bool model = low.size() > 4 && (low.ends_with(".glb") || low.ends_with(".obj"));
            if (!model && !low.ends_with(".mtl")) continue;
            char sig[96];
            std::snprintf(sig, sizeof sig, "|%lu:%lu:%lu", fd.nFileSizeLow, fd.ftLastWriteTime.dwLowDateTime, fd.ftLastWriteTime.dwHighDateTime);
            signature += name + sig;
            if (!model || out.size() >= kMaxModels) continue;
            out.push_back({name, read_file(g_lab_dir + L"\\" + fd.cFileName), false});
            taken[stem_id(name)] = true;
        } while (FindNextFileW(f, &fd));
        FindClose(f);
    }
    for (size_t i = 0; i < embedded::kCount && out.size() < kMaxModels; ++i) {
        std::string name = embedded::kFiles[i].name, low = partmodel::lower(name);
        if (!(low.ends_with(".glb") || low.ends_with(".obj")) || taken[stem_id(name)]) continue;
        out.push_back({name, std::string(reinterpret_cast<const char*>(embedded::kFiles[i].data), embedded::kFiles[i].size), true});
    }
    return out;
}

std::string mtl_for(const Source& s, const std::string& mtl) {
    if (!s.baked) return read_file(g_lab_dir + L"\\" + wide(mtl));
    for (size_t i = 0; i < embedded::kCount; ++i)
        if (mtl == embedded::kFiles[i].name) return std::string(reinterpret_cast<const char*>(embedded::kFiles[i].data), embedded::kFiles[i].size);
    return {};
}

// Converts every model and writes meshes, reports and the definition file. Returns false when nothing usable was
// written (no definitions to add).
bool build(bool force) {
    std::string signature;
    std::vector<Source> sources = gather(signature);
    if (!force && signature == g_signature && !g_json_path.empty()) return true;
    g_signature = signature;
    std::wstring components = g_game_dir + L"\\rom\\meshes\\components\\";
    std::string stock_text = read_file(components + wide(kStockMesh));
    std::vector<uint8_t> stock(stock_text.begin(), stock_text.end());
    std::vector<std::string> entries;
    std::map<std::string, bool> ids;
    std::string first;
    for (const Source& s : sources) {
        std::string stem = stem_id(s.file), id = part_id(s.file);
        if (id.empty() || ids[id]) { log(1, "%s: skipped (its name clashes with another model or has no letters)", s.file.c_str()); continue; }
        ids[id] = true;
        bool obj = partmodel::lower(s.file).ends_with(".obj");
        partmodel::Model m = s.bytes.empty() ? partmodel::Model{} : obj ? partmodel::from_obj(s.bytes, [&](const std::string& mtl) { return mtl_for(s, mtl); }) : partmodel::from_glb(s.bytes);
        if (s.bytes.empty()) m.error = "the file could not be read (or is over 16 MB)";
        std::string rep = partmodel::report(m, s.file);
        if (!s.baked) write_file(g_lab_dir + L"\\" + wide(stem) + L".report.txt", rep.data(), rep.size());
        if (!m.ok()) { log(1, "%s", rep.c_str()); continue; }
        std::string mesh_name = id;
        std::vector<uint8_t> mesh = partmodel::encode_mesh(stock, m, mesh_name);
        if (mesh.empty()) { log(2, "%s: the stock %s was not recognised (%zu bytes), so no mesh can be written", s.file.c_str(), kStockMesh, stock.size()); continue; }
        if (!write_file(components + wide(mesh_name) + L".mesh", mesh.data(), mesh.size())) { log(2, "%s: could not write its mesh into rom\\meshes\\components", s.file.c_str()); continue; }
        entries.push_back(definition(id, display_name(stem), s.file, m, "meshes/components/" + mesh_name + ".mesh"));
        if (first.empty()) first = id;
        log(m.warnings.empty() ? 0 : 1, "%s%s", s.baked ? "(built in) " : "", rep.c_str());
    }
    if (entries.empty()) { log(1, "no usable models in %s", utf8(g_lab_dir).c_str()); g_json_path.clear(); return false; }
    std::wstring file = g_lab_dir + L"\\anymodellab_parts.json";
    std::string json = definitions_json(entries);
    if (!write_file(file, json.data(), json.size())) { log(2, "could not write %s", utf8(file).c_str()); g_json_path.clear(); return false; }
    g_json_path = utf8(file);
    g_first_id = first;
    log(0, "%zu model part(s) ready", entries.size());
    return true;
}


// ================================================================== existing part meshes: export and replace
// Every part mesh in rom/meshes/components (stock ones and the ones our mods write at start-up) is exported to
// AnyModelLab/export/<mesh>.glb when it is missing there or the mesh is newer. An edited copy saved as
// AnyModelLab/replace/<mesh>.glb replaces that mesh at the next world load (the original is kept once in
// replace/backup and put back when the .glb is removed). Mods that rewrite their mesh at start-up get the
// replacement again at each world load.
bool newer(const std::wstring& a, const std::wstring& b) {   // a newer than b, or b missing
    WIN32_FILE_ATTRIBUTE_DATA fa{}, fb{};
    if (!GetFileAttributesExW(b.c_str(), GetFileExInfoStandard, &fb)) return true;
    if (!GetFileAttributesExW(a.c_str(), GetFileExInfoStandard, &fa)) return false;
    return CompareFileTime(&fa.ftLastWriteTime, &fb.ftLastWriteTime) > 0;
}
std::vector<std::wstring> list_files(const std::wstring& dir, const wchar_t* ext) {
    std::vector<std::wstring> out;
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW((dir + L"\\*" + ext).c_str(), &fd);
    if (f == INVALID_HANDLE_VALUE) return out;
    do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) out.push_back(fd.cFileName); } while (FindNextFileW(f, &fd) && out.size() < 4096);
    FindClose(f);
    return out;
}
std::wstring stem_of(const std::wstring& file) { return file.substr(0, file.find_last_of(L'.')); }

void export_part_meshes() {
    std::wstring components = g_game_dir + L"\\rom\\meshes\\components", out = g_lab_dir + L"\\export";
    CreateDirectoryW(out.c_str(), nullptr);
    int wrote = 0, failed = 0;
    for (const auto& file : list_files(components, L".mesh")) {
        std::wstring src = components + L"\\" + file, dst = out + L"\\" + stem_of(file) + L".glb";
        if (!newer(src, dst)) continue;
        auto m = partmodel::parse_static_mesh(read_file(src));
        if (!m.error.empty()) { ++failed; continue; }
        auto glb = partmodel::export_static_glb(utf8(stem_of(file)), m.vertices, m.indices);
        if (write_file(dst, glb.data(), glb.size())) ++wrote;
    }
    if (wrote || failed) log(0, "exported %d part meshes to %s (%d skipped)", wrote, utf8(out).c_str(), failed);
}

void apply_replacements() {
    std::wstring components = g_game_dir + L"\\rom\\meshes\\components", dir = g_lab_dir + L"\\replace", backups = dir + L"\\backup";
    CreateDirectoryW(dir.c_str(), nullptr);
    CreateDirectoryW(backups.c_str(), nullptr);
    std::map<std::wstring, bool> wanted;
    for (const auto& file : list_files(dir, L".glb")) {
        std::wstring stem = stem_of(file), target = components + L"\\" + stem + L".mesh", backup = backups + L"\\" + stem + L".mesh";
        std::string name = utf8(stem), rep = utf8(file) + "\n";
        wanted[stem] = true;
        std::string original = read_file(target);
        if (original.empty()) rep += "FAILED: there is no part mesh called " + name + ".mesh (use the name of a file in AnyModelLab\\export)\n";
        else {
            auto m = partmodel::from_glb(read_file(dir + L"\\" + file));
            if (!m.ok()) rep += "FAILED: " + (m.error.empty() ? std::string("no triangles") : m.error) + "\n";
            else {
                auto bytes = partmodel::write_static_mesh(name, m.vertices, m.indices);
                if (GetFileAttributesW(backup.c_str()) == INVALID_FILE_ATTRIBUTES && std::string(bytes.begin(), bytes.end()) != original)
                    write_file(backup, original.data(), original.size());
                if (std::string(bytes.begin(), bytes.end()) == original) rep += "OK: already in place\n";
                else if (write_file(target, bytes.data(), bytes.size())) rep += "OK: replaced " + name + ".mesh (" + std::to_string(m.triangles()) + " triangles)\n";
                else rep += "FAILED: could not write rom\\meshes\\components\\" + name + ".mesh\n";
                for (const auto& w : m.warnings) rep += "warning: " + w + "\n";
                log(0, "replace %s", rep.c_str());
            }
        }
        write_file(dir + L"\\" + stem + L".report.txt", rep.data(), rep.size());
    }
    // A removed replacement: put the original back.
    for (const auto& file : list_files(backups, L".mesh")) {
        std::wstring stem = stem_of(file);
        if (wanted[stem]) continue;
        std::string original = read_file(backups + L"\\" + file);
        if (!original.empty() && write_file(components + L"\\" + file, original.data(), original.size())) {
            DeleteFileW((backups + L"\\" + file).c_str());
            log(0, "restored the original %s", utf8(file).c_str());
        }
    }
}

// ================================================================== part definitions (AnyLaser's route)
using string_ctor_t = void (*)(anymaker::gc_string_view*, const char*);
using get_definition_t = void (*)(const void** ret, const void* container, const anymaker::gc_string_view* id);
using add_definitions_t = void (*)(void* container, const void* file);
using file_ctor_t = void (*)(void* file);
using file_load_t = void (*)(bool* ret, void* file, const void* path);
struct GamePath { int32_t store; uint32_t pad; anymaker::gc_string_view path; };   // file.path (24 bytes)
static_assert(sizeof(GamePath) == 24, "file.path");

string_ctor_t g_string_ctor;
get_definition_t g_get_definition;
anymaker::cell_hook h_add_definitions;
file_ctor_t g_file_ctor, g_file_dtor;
file_load_t g_file_load;
std::thread::id g_adding;

bool add_ours(void* container, int32_t store, const std::string& text) {
    static std::string kept[4];   // $string_ctor_cstr makes a non-owning view: the characters must outlive the call
    static int next;
    std::string& chars = kept[next++ % 4];
    chars = text;
    GamePath path{store, 0, {}};
    g_string_ctor(&path.path, chars.c_str());
    alignas(16) uint8_t file[64]{};
    g_file_ctor(file);
    bool ok = false;
    g_file_load(&ok, file, &path);
    if (ok) {
        g_adding = std::this_thread::get_id();
        reinterpret_cast<add_definitions_t>(h_add_definitions.original)(container, file);
        g_adding = {};
    }
    g_file_dtor(file);
    return ok;
}

bool already_added(void* container, const std::string& id) {
    if (!g_get_definition || !g_string_ctor || id.empty()) return false;
    static std::string kept;
    kept = id;
    anymaker::gc_string_view view{};
    g_string_ctor(&view, kept.c_str());
    const void* found = nullptr;
    g_get_definition(&found, container, &view);
    return found != nullptr;
}

void hk_add_definitions(void* container, const void* file) {
    reinterpret_cast<add_definitions_t>(h_add_definitions.original)(container, file);
    if (!g_ready.load() || g_adding == std::this_thread::get_id() || !container) return;
    std::lock_guard lock(g_build_mutex);
    export_part_meshes();       // after the other mods have written theirs at start-up
    apply_replacements();
    if (already_added(container, g_first_id)) return;
    if (!build(false)) return;
    std::string forward = g_json_path;
    for (char& c : forward) if (c == '\\') c = '/';
    bool ok = add_ours(container, kStoreSystem, g_json_path) || add_ours(container, kStoreSystem, forward);
    static std::atomic<int> logs{8};
    if (logs.fetch_sub(1) > 0) log(ok ? 0 : 2, ok ? "model parts added to the game's parts (%s)" : "could not load the model part definitions from %s", g_json_path.c_str());
}


// ================================================================== zombie looks
using add_definitions2_t = void (*)(void* container, const void* file);
anymaker::cell_hook h_zombie_add;
file_ctor_t g_zfile_ctor, g_zfile_dtor;
file_load_t g_zfile_load;
std::string g_zombie_json, g_zombie_first, g_zombie_signature;
thread_local bool t_zadding = false;

void export_stock_zombies() {
    std::wstring dir = g_lab_dir + L"\\zombies", stock_dir = dir + L"\\stock";
    CreateDirectoryW(dir.c_str(), nullptr);
    CreateDirectoryW(stock_dir.c_str(), nullptr);
    std::vector<std::string> looks = {"venom_zombie"};
    for (char c = 'a'; c <= 'x'; ++c) looks.push_back(std::string("zombie_") + c);
    int wrote = 0;
    for (const auto& look : looks) {
        std::wstring out = stock_dir + L"\\" + wide(look) + L".glb";
        if (GetFileAttributesW(out.c_str()) != INVALID_FILE_ATTRIBUTES) continue;
        std::string rel = zombie_stock_path(look);
        for (char& c : rel) if (c == '/') c = '\\';
        auto a = zombiemodel::parse_anim(read_file(g_game_dir + L"\\rom\\" + wide(rel), 32u << 20));
        if (!a.ok()) { log(1, "stock zombie %s not exported: %s", look.c_str(), a.error.c_str()); continue; }
        auto glb = zombiemodel::export_glb(a);
        if (write_file(out, glb.data(), glb.size())) ++wrote;
    }
    if (wrote) log(0, "exported %d stock zombie looks to %s", wrote, utf8(stock_dir).c_str());
}

bool build_zombies() {
    std::wstring dir = g_lab_dir + L"\\zombies";
    std::string signature;
    std::vector<std::string> files;
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (f != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            std::string name = utf8(fd.cFileName), low = partmodel::lower(name);
            if (!low.ends_with(".glb") && !low.ends_with(".txt")) continue;
            char sig[96];
            std::snprintf(sig, sizeof sig, "|%lu:%lu:%lu", fd.nFileSizeLow, fd.ftLastWriteTime.dwLowDateTime, fd.ftLastWriteTime.dwHighDateTime);
            if (!low.ends_with(".report.txt")) signature += name + sig;
            if (low.ends_with(".glb") && files.size() < kMaxModels) files.push_back(name);
        } while (FindNextFileW(f, &fd));
        FindClose(f);
    }
    if (signature == g_zombie_signature && !g_zombie_json.empty()) return true;
    g_zombie_signature = signature;
    g_zombie_json.clear();
    if (files.empty()) return false;
    std::string stock = read_file(g_game_dir + L"\\rom\\data\\zombie_definitions.json");
    std::wstring out_dir = g_game_dir + L"\\rom\\animations\\anymodellab";
    CreateDirectoryW(out_dir.c_str(), nullptr);
    std::vector<std::string> entries;
    std::string first;
    for (const auto& file : files) {
        std::string stem = stem_id(file), base = zombie_base(stem), id = kIdPrefix + stem, rep = file + "\n";
        std::wstring wstem = wide(stem);
        auto fail = [&](const std::string& why) { rep += "FAILED: " + why + "\n"; log(1, "zombie %s: %s", file.c_str(), why.c_str()); };
        if (base.empty()) fail("the file name must start with the stock look it was made from, e.g. zombie_c_helmet.glb or venom_zombie_big.glb");
        else if (base == stem) fail("rename it: a model named exactly like a stock look (" + base + ") would be the same zombie");
        else {
            std::string rel = zombie_stock_path(base);
            for (char& c : rel) if (c == '/') c = '\\';
            auto src = zombiemodel::parse_anim(read_file(g_game_dir + L"\\rom\\" + wide(rel), 32u << 20));
            auto model = partmodel::from_glb(read_file(dir + L"\\" + wide(file)));
            auto skinned = zombiemodel::skin_like(src, model);
            if (!src.ok()) fail("stock look " + base + " could not be read: " + src.error);
            else if (!skinned.error.empty()) fail(skinned.error);
            else {
                std::wstring settings_path = dir + L"\\" + wstem + L".txt";
                std::string settings_text = read_file(settings_path);
                if (settings_text.empty()) { settings_text = kDefaultSettings; if (base == "venom_zombie") settings_text.replace(settings_text.find("kind = basic "), 13, "kind = acid  "); write_file(settings_path, settings_text.data(), settings_text.size()); }
                auto bytes = zombiemodel::write_anim(id, skinned.vertices, skinned.indices, src.skeleton);
                bool ok = write_file(out_dir + L"\\" + wide(id) + L".anim", bytes.data(), bytes.size());
                auto lod = zombiemodel::write_anim(id + "_lod", skinned.vertices, skinned.indices, src.skeleton);
                ok = ok && write_file(out_dir + L"\\" + wide(id) + L"_lod.anim", lod.data(), lod.size());
                std::string err;
                std::string entry = ok ? zombie_entry(stock, id, display_name(stem), "animations/anymodellab/" + id + ".anim", parse_settings(settings_text), base == "venom_zombie" ? "acid" : "basic", err) : std::string();
                if (!ok) fail("could not write into rom\\animations\\anymodellab");
                else if (entry.empty()) fail(err);
                else {
                    entries.push_back(entry);
                    if (first.empty()) first = id;
                    char line[160];
                    std::snprintf(line, sizeof line, "OK: zombie kind %s from %s, %zu triangles\n", id.c_str(), base.c_str(), skinned.indices.size() / 3);
                    rep += line;
                    for (auto& w : skinned.warnings) rep += "warning: " + w + "\n";
                    log(skinned.warnings.empty() ? 0 : 1, "%s", rep.c_str());
                }
            }
        }
        write_file(dir + L"\\" + wstem + L".report.txt", rep.data(), rep.size());
    }
    if (entries.empty()) return false;
    std::wstring json_file = g_lab_dir + L"\\anymodellab_zombies.json";
    std::string json = definitions_json(entries);
    if (!write_file(json_file, json.data(), json.size())) return false;
    g_zombie_json = utf8(json_file);
    g_zombie_first = first;
    log(0, "%zu zombie kind(s) ready", entries.size());
    return true;
}

bool zombie_present(const void* container, const std::string& id) {
    bool found = false;
    vehicle_reads::for_each_ref(static_cast<const uint8_t*>(container) + 8, 4096, [&](uint8_t* def) {
        if (anymaker::readable(def, sizeof(anymaker::gc_string_view))) {
            anymaker::gc_string_view s; std::memcpy(&s, def, sizeof s);
            if (s.data && s.length == int64_t(id.size()) && anymaker::readable(s.data, id.size()) && std::memcmp(s.data, id.data(), id.size()) == 0) { found = true; return false; }
        }
        return true;
    });
    return found;
}

void hk_zombie_add(void* container, const void* file) {
    reinterpret_cast<add_definitions2_t>(h_zombie_add.original)(container, file);
    if (!g_ready.load() || t_zadding || !container) return;
    std::lock_guard lock(g_build_mutex);
    if (!build_zombies() || zombie_present(container, g_zombie_first)) return;
    static std::string kept[4];
    static int next;
    bool ok = false;
    for (int attempt = 0; attempt < 2 && !ok; ++attempt) {
        std::string& chars = kept[next++ % 4];
        chars = g_zombie_json;
        if (attempt) for (char& c : chars) if (c == '\\') c = '/';
        GamePath path{kStoreSystem, 0, {}};
        g_string_ctor(&path.path, chars.c_str());
        alignas(16) uint8_t zfile[64]{};
        g_zfile_ctor(zfile);
        g_zfile_load(&ok, zfile, &path);
        if (ok) { t_zadding = true; reinterpret_cast<add_definitions2_t>(h_zombie_add.original)(container, zfile); t_zadding = false; }
        g_zfile_dtor(zfile);
    }
    static std::atomic<int> logs{8};
    if (logs.fetch_sub(1) > 0) log(ok ? 0 : 2, ok ? "zombie kinds added (%s)" : "could not load the zombie definitions from %s", g_zombie_json.c_str());
}

// ================================================================== install (background thread)
void install_hooks() {
    using namespace anymaker::experimental;
    for (int attempt = 0; attempt < 180 && !g_stop; ++attempt) {
        if (attempt) Sleep(1000);
        if (!matching_build()) { if (attempt == 0) log(1, "game build does not match the SDK reference; AnyModelLab stays off"); return; }
        int roots = -1;
        void** add = route::cell(bind::definitions_add_definitions, &roots);
        auto ctor = reinterpret_cast<file_ctor_t>(route::function(bind::definition_file_ctor));
        auto dtor = reinterpret_cast<file_ctor_t>(route::function(bind::definition_file_dtor));
        auto load = reinterpret_cast<file_load_t>(route::function(bind::definition_file_load));
        auto sc = reinterpret_cast<string_ctor_t>(native(anymaker::sym::string_ctor_cstr_rva));
        if (add && !route::add_cell_ok(add)) add = nullptr;
        if (load && !route::file_load_ok((void*)load)) load = nullptr;
        if (!add || !ctor || !dtor || !load || !sc) {
            if (attempt == 20 || attempt == 179)
                log(attempt == 179 ? 2 : 1, "%s the game functions (route root matches %d, add=%d file ctor=%d dtor=%d load=%d string=%d)",
                    attempt == 179 ? "could not locate" : "still looking for", roots, !!add, !!ctor, !!dtor, !!load, !!sc);
            continue;
        }
        g_file_ctor = ctor; g_file_dtor = dtor; g_file_load = load; g_string_ctor = sc;
        g_get_definition = reinterpret_cast<get_definition_t>(route::function(bind::definitions_get_by_id));
        {
            std::lock_guard lock(g_build_mutex);
            if (!build(true)) { log(1, "no model parts to add; put .glb files in %s and restart", utf8(g_lab_dir).c_str()); }
        }
        if (!h_add_definitions.install(add, (void*)&hk_add_definitions)) { log(2, "the definitions hook cell was already taken or not writable; AnyModelLab is off"); return; }
        // Zombie looks: optional, the parts work without them.
        export_stock_zombies();
        void** zadd = route::cell(bind::zombie_add_definitions);
        g_zfile_ctor = reinterpret_cast<file_ctor_t>(route::function(bind::zombie_file_ctor));
        g_zfile_dtor = reinterpret_cast<file_ctor_t>(route::function(bind::zombie_file_dtor));
        g_zfile_load = reinterpret_cast<file_load_t>(route::function(bind::zombie_file_load));
        if (!zadd || !g_zfile_ctor || !g_zfile_dtor || !g_zfile_load) log(1, "zombie definition functions not found (add=%d ctor=%d dtor=%d load=%d); zombie looks are off", !!zadd, !!g_zfile_ctor, !!g_zfile_dtor, !!g_zfile_load);
        else if (!h_zombie_add.install(zadd, (void*)&hk_zombie_add)) log(1, "the zombie definitions hook cell was taken; zombie looks are off");
        else { std::lock_guard lock(g_build_mutex); build_zombies(); }
        g_ready = true;
        log(0, "Ready after %d s. Model folder: %s", attempt, utf8(g_lab_dir).c_str());
        return;
    }
}
}  // namespace
}  // namespace anymodellab

using namespace anymodellab;
extern "C" __declspec(dllexport) bool AnyAPI_ModInit(const AnyModHostV1* h, AnyModCallbacksV1* out) {
    if (!h || !out || h->struct_size != sizeof(*h) || h->abi != ANYAPI_MOD_ABI || out->struct_size != sizeof(*out)) return false;
    host = *h; out->id = kModId;
    out->shutdown = [](void*) { g_stop = true; h_zombie_add.remove((void*)&hk_zombie_add); h_add_definitions.remove((void*)&hk_add_definitions); };
    return true;
}
extern "C" __declspec(dllexport) void AnyAPI_ModReady() {
    if (!find_dirs()) { log(2, "could not find the game folder; AnyModelLab is off"); return; }
    std::thread(install_hooks).detach();   // resolving scans game memory; keep it off the loader thread
}
