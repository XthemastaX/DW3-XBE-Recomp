// Code mods: other people's Lua scripts and opcode changes (CODE_MODS.md). mods\<folder>\ with a mod.toml and a main.lua,
// [[patch]]es or both.
//
// The game's program is compiled to DW3.dll on the player's PC, so a script can't change its opcodes in memory. What it
// can do instead: read and write the game's memory, run on each frame or on a timer, and hook an address of the Xbox
// program. A hooked address is named in mod.toml ([[hook]] at, optional to): the start-up build (sdk
// runtime/app/game_code.cpp) gets it through CodeModHooks and puts a call to Dw3ModHook / Dw3ModSkip there, with the
// hook's number. So hooks need a build when a mod is added, updated or taken away; switching a mod on and off after
// that takes effect at once, the call just finds it off.
//
// A [[patch]] (new bytes or assembly for some of the game's instructions, src/game/code_patches.cpp) is such a hook too:
// its code goes into a block of the game's memory at kCodeAt, the start-up build translates it with the rest
// ([mod_code]), and Dw3ModSkip at the patched address jumps there while the mod is on.
//
// Off until the player turns one on (F2 > Code mods), with a warning and a copy of the save; the choice holds for the
// mod's files as they were then, a changed mod asks again. Scripts get no files, no programs and no network, 64 MB of
// memory and a quarter of a second a call. A script that fails is stopped, the game goes on.
//
// Threads: scripts run on the game's threads only, one at a time per mod (Mod::lock). The Mods window sets wishes
// (Mod::want, Mod::reload), which the next frame carries out.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <variant>
#include <vector>

#include <imgui.h>
#include <toml++/toml.hpp>

#include "app/app.h"
#include "core/log.h"
#include "game/code_mods.h"
#include "game/code_patches.h"
#include "game/restart.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xbe/xbe.h"

// compiled as C++ (CMakeLists.txt): an error unwinds as an exception, not a longjmp over this file's objects
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"

namespace kernel {
extern const xbe::Image* g_image;   // the running xbe, parsed (sdk/runtime/kernel/boot.cpp)
}

namespace dw3 {

bool InBattle();     // src/game/soft_reset.cpp
bool XlInstalled();  // src/game/xl_mode.cpp

namespace {

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

constexpr int kApi = 1;                      // mod.toml's api: what the scripts here can use
constexpr size_t kMaxHooks = 256;            // a mod
constexpr size_t kMaxMemory = 64u << 20;     // a script
constexpr uint32_t kMaxGuestMemory = 1u << 20;   // mem.alloc, a mod
constexpr int kCallMs = 250, kStartMs = 2000;    // a call, main.lua itself
constexpr int kMaxPrints = 1000;
constexpr uint32_t kCodeAt = 0x7E000000, kMaxCode = 0x100000;   // the patches' code and data: far above what the game uses
constexpr int kStartedFrames = 600;          // the game got past its start

struct Hook {
    uint32_t at = 0, to = 0;
    bool skips = false, ret = false, after = false;
    std::atomic<int> fn{LUA_NOREF};
    std::atomic<uint32_t> count{0};
};

struct Option {
    enum class Kind { Whole, Number, Switch, Choice } kind = Kind::Whole;
    std::string key, label, tip;
    double min = 0, max = 100, standard = 0;
    std::vector<std::string> choices;
    std::atomic<double> value{0};
};

struct Timer {
    int id = 0, fn = LUA_NOREF;
    Clock::time_point next;
    std::chrono::milliseconds every{0};   // 0: once
};

struct Mod {
    fs::path dir;
    std::string folder, name, author, version, description, hash;
    bool requires_xl = false;
    int priority = 0;
    std::vector<std::unique_ptr<Hook>> hooks;
    std::vector<std::unique_ptr<Option>> options;
    std::vector<std::unique_ptr<CodePatch>> patches;
    bool script = false;        // it has a main.lua
    CodeBlock block;            // the patches' code and data
    uint32_t code_at = 0;       // ... its place in the game's memory, this start
    std::string refused;        // why it can't be turned on (a bad mod.toml)

    std::string allowed;        // the hash the player turned it on with (code_mods.toml)
    bool on = false;            // the player's choice
    bool built = false;         // its hooks and patches are in the game code of this start
    bool changed = false;       // ... and others are in its files since (ReadAgain)

    std::atomic<bool> want{false}, reload{false}, running{false};
    std::mutex text_lock;
    std::string error;          // why it stopped, for the Mods window

    std::mutex lock;            // the script's state, below
    lua_State* lua = nullptr;
    X86Context* ctx = nullptr;  // in a hook
    uint32_t at = 0;            // ... its address
    Clock::time_point deadline;
    size_t memory = 0;
    int prints = 0;
    bool warned_code = false;
    std::map<std::string, std::vector<int>> events;
    std::vector<Timer> timers;
    int next_timer = 1, cpu = LUA_NOREF;
    std::vector<std::pair<uint32_t, uint32_t>> blocks;   // mem.alloc: address, size; given again after a restart
    size_t next_block = 0;

    void Error(const std::string& e) {
        std::lock_guard<std::mutex> g(text_lock);
        error = e;
    }
    std::string Error() {
        std::lock_guard<std::mutex> g(text_lock);
        return error;
    }
    bool NeedsBuild() const { return !hooks.empty() || !patches.empty(); }
    bool Allowed() const { return refused.empty() && !allowed.empty() && allowed == hash; }
};

std::vector<std::unique_ptr<Mod>> g_mods;   // fixed after CodeModsInit
struct Slot {
    Mod* mod;
    Hook* hook;         // null: a patch
    CodePatch* patch;
};
std::vector<Slot> g_slots;       // by the number the game code calls with
uint32_t g_code_size = 0;        // the patches' block
bool g_code_ready = false;       // ... is in the game's memory
bool g_no_hooks = false;         // the compiler folder is gone: no hook can be added
bool g_image_ready = false;      // the game's memory is there
bool g_battle = false;
int g_frames = 0;
bool g_marker = false;
std::string g_notice;            // the Mods window's line about the last start

using Shared = std::variant<lua_Integer, lua_Number, bool, std::string>;
std::mutex g_shared_lock;
std::map<std::string, Shared> g_shared;

fs::path ModsDir() { return app::ExeDir() / "mods"; }
fs::path ChoicesFile() { return ModsDir() / "code_mods.toml"; }
fs::path MarkerFile() { return ModsDir() / ".code_mods_starting"; }

std::string Lower(std::string s) {
    for (char& c : s) c = char(std::tolower(uint8_t(c)));
    return s;
}

std::string Hex(uint32_t v) {
    char s[16];
    std::snprintf(s, sizeof(s), "0x%X", v);
    return s;
}

std::string ReadAll(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), {});
}

bool Identifier(const std::string& s) {
    if (s.empty() || s.size() > 40 || std::isdigit(uint8_t(s[0]))) return false;
    return std::all_of(s.begin(), s.end(), [](char c) { return std::isalnum(uint8_t(c)) || c == '_'; });
}

// ---- mod.toml ----

// what the player said yes to: mod.toml, the scripts and the assembly
std::string HashOf(const fs::path& dir) {
    std::vector<fs::path> files;
    std::error_code ec;
    for (auto& e : fs::directory_iterator(dir, ec))
        if (std::string type = Lower(e.path().extension().string()); e.is_regular_file(ec) && (type == ".lua" || type == ".asm" || Lower(e.path().filename().string()) == "mod.toml"))
            files.push_back(e.path());
    std::sort(files.begin(), files.end());
    std::vector<uint8_t> all;
    for (const fs::path& f : files) {
        std::string text = Lower(f.filename().string()) + "\n" + ReadAll(f);
        std::string size = std::to_string(text.size()) + "\n";
        all.insert(all.end(), size.begin(), size.end());
        all.insert(all.end(), text.begin(), text.end());
    }
    return app::Sha1(all);
}

bool Address(const toml::node* n, uint32_t& out) {
    if (!n) return false;
    if (auto i = n->value_exact<int64_t>()) {
        if (*i <= 0 || *i > 0xFFFFFFFFll) return false;
        out = uint32_t(*i);
        return true;
    }
    auto s = n->value_exact<std::string>();
    if (!s) return false;
    char* end = nullptr;
    unsigned long long v = std::strtoull(s->c_str(), &end, 16);
    if (end == s->c_str() || *end || !v || v > 0xFFFFFFFFull) return false;
    out = uint32_t(v);
    return true;
}

// the port's own hooks (compiler\config), true: after the instruction. A mod's jump must not leave one of them out
const std::map<uint32_t, bool>& PortHooks() {
    static const std::map<uint32_t, bool> hooks = [] {
        std::map<uint32_t, bool> out;
        fs::path dir = app::ExeDir() / "compiler" / "config";
        std::ifstream named(dir / "DW3.config");
        std::string config = "game.toml";
        if (named) std::getline(named, config);
        while (!config.empty() && std::isspace(uint8_t(config.back()))) config.pop_back();
        try {
            toml::table t = toml::parse_file((dir / config).string());
            if (auto a = t["hook"].as_array())
                for (auto& e : *a)
                    if (auto h = e.as_table())
                        if (auto at = (*h)["at"].value<int64_t>()) out[uint32_t(*at)] |= (*h)["after"].value_or(false);
        } catch (const toml::parse_error&) {
        }
        return out;
    }();
    return hooks;
}

void ReadHooks(Mod& m, const toml::table& t) {
    auto a = t["hook"].as_array();
    if (!a) {
        if (t.contains("hook")) m.refused = "mod.toml: hooks are written [[hook]], with two brackets";
        return;
    }
    std::set<uint32_t> seen;
    for (auto& e : *a) {
        auto t2 = e.as_table();
        auto h = std::make_unique<Hook>();
        if (!t2 || !Address(t2->get("at"), h->at)) {
            m.refused = "mod.toml: a [[hook]] without an address (at = 0x...)";
            return;
        }
        if (!seen.insert(h->at).second) {
            m.refused = "mod.toml: " + Hex(h->at) + " is there twice, one [[hook]] an address";
            return;
        }
        h->after = (*t2)["after"].value_or(false);
        if (const toml::node* to = t2->get("to")) {
            h->skips = true;
            h->ret = to->value_or(std::string()) == "ret";
            if (!h->ret && !Address(to, h->to)) {
                m.refused = "mod.toml: the hook at " + Hex(h->at) + ": to is an address or \"ret\"";
                return;
            }
            if (!h->ret && h->to > h->at && !(*t2)["skip_port_hooks"].value_or(false)) {
                auto it = PortHooks().upper_bound(h->at);
                if (it != PortHooks().end() && it->first < h->to) {
                    m.refused = "The jump from " + Hex(h->at) + " to " + Hex(h->to) + " leaves out " + Hex(it->first) +
                                ", where the PC port has code of its own";
                    return;
                }
            }
        }
        m.hooks.push_back(std::move(h));
        if (m.hooks.size() > kMaxHooks) {
            m.refused = "mod.toml: more than " + std::to_string(kMaxHooks) + " hooks";
            return;
        }
    }
}

bool Overlap(const CodePatch& a, const CodePatch& b) { return a.at < b.End() && b.at < a.End(); }
// the patch leaves the hooked instruction out (at its very start the hook runs first, unless it is for after it)
bool Hides(const CodePatch& p, const Hook& h) { return (h.at > p.at && h.at < p.End()) || (h.at == p.at && h.after); }

void ReadPatches(Mod& m, const toml::table& t) {
    auto a = t["patch"].as_array();
    if (!a) {
        if (t.contains("patch")) m.refused = "mod.toml: patches are written [[patch]], with two brackets";
        return;
    }
    for (auto& e : *a) {
        auto t2 = e.as_table();
        auto p = std::make_unique<CodePatch>();
        if (!t2 || !Address(t2->get("at"), p->at)) {
            m.refused = "mod.toml: a [[patch]] without an address (at = 0x...)";
            return;
        }
        std::string where = "mod.toml: the patch at " + Hex(p->at);
        if (!ReadHexBytes((*t2)["expect"].value_or(std::string()), p->expect)) {
            m.refused = where + " needs the game's bytes there: expect = \"8B 13\"";
            return;
        }
        auto bytes = (*t2)["bytes"].value<std::string>(), text = (*t2)["asm"].value<std::string>(), file = (*t2)["code"].value<std::string>();
        if (int(bytes.has_value()) + int(text.has_value()) + int(file.has_value()) != 1) {
            m.refused = where + " needs one of bytes, asm and code";
            return;
        }
        if (bytes && (!ReadHexBytes(*bytes, p->bytes) || p->bytes.size() != p->expect.size())) {
            m.refused = where + ": bytes needs as many bytes as expect, " + std::to_string(p->expect.size()) + " (longer code goes in asm)";
            return;
        }
        if (text) p->text = *text, p->file = "asm at " + Hex(p->at);
        if (file) {
            bool plain = file->size() > 4 && file->size() < 64 && Lower(file->substr(file->size() - 4)) == ".asm" &&
                         std::all_of(file->begin(), file->end(), [](char c) { return std::isalnum(uint8_t(c)) || c == '_' || c == '-' || c == '.'; });
            std::error_code ec;
            if (!plain || !fs::is_regular_file(m.dir / *file, ec)) {
                m.refused = where + ": code is an .asm file in the mod's folder (letters, digits, _ and -)";
                return;
            }
            p->file = *file;
            p->text = ReadAll(m.dir / *file);
        }
        if (!(*t2)["skip_port_hooks"].value_or(false)) {
            auto it = PortHooks().lower_bound(p->at);
            if (it != PortHooks().end() && it->first == p->at && !it->second) ++it;   // it runs before the patch
            if (it != PortHooks().end() && it->first < p->End()) {
                m.refused = "The patch at " + Hex(p->at) + " replaces " + Hex(it->first) + ", where the PC port has code of its own";
                return;
            }
        }
        for (auto& q : m.patches)
            if (Overlap(*p, *q)) {
                m.refused = where + " and the one at " + Hex(q->at) + " replace the same bytes";
                return;
            }
        for (auto& h : m.hooks)
            if (Hides(*p, *h)) {
                m.refused = where + " replaces the instruction its hook at " + Hex(h->at) + " is on";
                return;
            }
        m.patches.push_back(std::move(p));
        if (m.patches.size() > kMaxHooks) {
            m.refused = "mod.toml: more than " + std::to_string(kMaxHooks) + " patches";
            return;
        }
    }
    std::vector<CodeOption> options;
    for (auto& o : m.options) options.push_back({o->key, o->kind == Option::Kind::Number});
    std::string source, error;
    if (!PatchSource(m.patches, options, source, error)) m.refused = error;
}

void ReadOptions(Mod& m, const toml::table& t) {
    auto a = t["option"].as_array();
    if (!a) return;
    std::set<std::string> seen;
    for (auto& e : *a) {
        auto o = std::make_unique<Option>();
        auto t2 = e.as_table();
        o->key = t2 ? (*t2)["key"].value_or(std::string()) : std::string();
        if (!Identifier(o->key) || !seen.insert(o->key).second) {
            m.refused = "mod.toml: an [[option]] needs a key of its own (letters, digits, _)";
            return;
        }
        o->label = (*t2)["label"].value_or(o->key);
        o->tip = (*t2)["description"].value_or(std::string());
        const toml::node* standard = t2->get("default");
        if (auto c = (*t2)["choices"].as_array()) {
            o->kind = Option::Kind::Choice;
            for (auto& x : *c) o->choices.push_back(x.value_or(std::string("?")));
            o->min = 1, o->max = double(o->choices.size());
            o->standard = standard ? standard->value_or(1.0) : 1;
        } else if (standard && standard->is_boolean()) {
            o->kind = Option::Kind::Switch;
            o->min = 0, o->max = 1;
            o->standard = standard->value_or(false) ? 1 : 0;
        } else {
            const toml::node *lo = t2->get("min"), *hi = t2->get("max");
            bool real = (standard && standard->is_floating_point()) || (lo && lo->is_floating_point()) || (hi && hi->is_floating_point());
            o->kind = real ? Option::Kind::Number : Option::Kind::Whole;
            o->min = lo ? lo->value_or(0.0) : 0;
            o->max = hi ? hi->value_or(100.0) : 100;
            o->standard = standard ? standard->value_or(o->min) : o->min;
        }
        if (!(o->max >= o->min) || std::fabs(o->min) > 1e9 || std::fabs(o->max) > 1e9) {
            m.refused = "mod.toml: the option " + o->key + " has no values to pick from";
            return;
        }
        o->standard = std::clamp(o->standard, o->min, o->max);
        o->value = o->standard;
        m.options.push_back(std::move(o));
    }
}

void ReadMod(Mod& m) {
    m.name = m.folder;
    m.author = "unknown";
    m.hash = HashOf(m.dir);
    std::error_code ec;
    m.script = fs::exists(m.dir / "main.lua", ec);
    toml::table t;
    try {
        t = toml::parse_file((m.dir / "mod.toml").string());
    } catch (const toml::parse_error& err) {
        std::ostringstream where;
        where << "mod.toml, line " << err.source().begin.line << ": " << err.description();
        m.refused = where.str();
        return;
    }
    m.name = t["name"].value_or(m.folder);
    m.author = t["author"].value_or(std::string("unknown"));
    m.version = t["version"].value_or(std::string());
    m.description = t["description"].value_or(std::string());
    m.requires_xl = t["requires_xl"].value_or(false);
    m.priority = int(t["priority"].value_or(int64_t(0)));
    if (t["api"].value_or(int64_t(1)) > kApi) {
        m.refused = "Made for a newer version of the game";
        return;
    }
    ReadHooks(m, t);
    if (!m.script && !m.hooks.empty()) m.refused = "mod.toml has a [[hook]], but there is no main.lua";
    if (m.refused.empty()) ReadOptions(m, t);
    if (m.refused.empty()) ReadPatches(m, t);
}

// ---- the player's choices: mods\code_mods.toml ----

void ReadChoices() {
    toml::table t;
    try {
        std::error_code ec;
        if (!fs::exists(ChoicesFile(), ec)) return;
        t = toml::parse_file(ChoicesFile().string());
    } catch (const toml::parse_error&) {
        LOGW("code mods: mods\\code_mods.toml can't be read, all of them off");
        return;
    }
    for (auto& m : g_mods) {
        auto c = t[m->folder].as_table();
        if (!c) continue;
        m->allowed = (*c)["allowed"].value_or(std::string());
        m->on = (*c)["on"].value_or(false) && m->Allowed();
        if (auto o = (*c)["options"].as_table())
            for (auto& x : m->options)
                if (auto v = o->get(x->key)) x->value = std::clamp(v->value_or(x->standard), x->min, x->max);
    }
}

void SaveChoices() {
    toml::table t;
    for (auto& m : g_mods) {
        toml::table options;
        for (auto& o : m->options)
            if (o->value != o->standard) options.insert(o->key, o->value.load());
        if (m->allowed.empty() && options.empty()) continue;
        toml::table c{{"allowed", m->allowed}, {"on", m->on}};
        if (!options.empty()) c.insert("options", options);
        t.insert(m->folder, c);
    }
    std::ofstream f(ChoicesFile());
    f << "# the code mods turned on in the Mods window (F2), and their options\n" << t << "\n";
}

// ---- what a script can use ----

Mod& Self(lua_State* L) { return **static_cast<Mod**>(lua_getextraspace(L)); }

void* Alloc(void* ud, void* p, size_t old, size_t size) {
    Mod& m = *static_cast<Mod*>(ud);
    if (!p) old = 0;
    if (!size) {
        std::free(p);
        m.memory -= old;
        return nullptr;
    }
    if (size > old && m.memory + (size - old) > kMaxMemory) return nullptr;
    void* n = std::realloc(p, size);
    if (n) m.memory += size - old;
    return n;
}

// every 10000 steps; over its time, every step from then on, so a script can't catch the error and go on
void CountSteps(lua_State* L, lua_Debug*) {
    if (Clock::now() < Self(L).deadline) return;
    lua_sethook(L, CountSteps, LUA_MASKCOUNT, 1);
    luaL_error(L, "the script took too long (an endless loop?)");
}

// numbers as scripts write them: 1.5 * 100 is a whole number to them, and -1 or 0xFFFFFFFF the same register
uint32_t Whole(lua_State* L, int i) {
    if (lua_isinteger(L, i)) return uint32_t(lua_tointeger(L, i));
    if (lua_isboolean(L, i)) return lua_toboolean(L, i);
    lua_Number n = luaL_checknumber(L, i);
    if (!(std::fabs(n) < 9e15)) luaL_error(L, "%f is not a number the game can take", n);
    return uint32_t(int64_t(n));
}

uint32_t Memory(lua_State* L, int i, uint32_t size) {
    uint32_t va = Whole(L, i);
    if (!size) return va;
    uint64_t last = uint64_t(va) + size - 1;
    if (last > 0xFFFFFFFFull) luaL_error(L, "address %s is not the game's memory", Hex(va).c_str());
    for (uint64_t p = va & ~(mem::kPage - 1); p <= last; p += mem::kPage)
        if (!mem::IsCommitted(uint32_t(p))) luaL_error(L, "address %s is not the game's memory", Hex(va).c_str());
    return va;
}

uint32_t MemoryToWrite(lua_State* L, int i, uint32_t size) {
    uint32_t va = Memory(L, i, size);
    Mod& m = Self(L);
    if (!m.warned_code && kernel::g_image)
        for (const auto& s : kernel::g_image->sections)
            if (s.name == ".text" && va >= s.va && va < s.va + s.vsize) {
                m.warned_code = true;
                LOGR("code mods: [%s] writes to %s, in the game's program: changed opcodes do nothing in the PC port, use a [[hook]]",
                     m.folder.c_str(), Hex(va).c_str());
            }
    return va;
}

template <typename T>
int Read(lua_State* L) {
    T v;
    std::memcpy(&v, kernel::g_base + Memory(L, 1, sizeof(T)), sizeof(T));
    if constexpr (std::is_floating_point_v<T>) lua_pushnumber(L, v);
    else lua_pushinteger(L, lua_Integer(v));
    return 1;
}

template <typename T>
int Write(lua_State* L) {
    T v;
    if constexpr (std::is_floating_point_v<T>) v = T(luaL_checknumber(L, 2));
    else v = T(Whole(L, 2));
    std::memcpy(kernel::g_base + MemoryToWrite(L, 1, sizeof(T)), &v, sizeof(T));
    return 0;
}

uint32_t Length(lua_State* L, int i) {
    lua_Integer n = luaL_checkinteger(L, i);
    if (n < 0 || n > 0x100000) luaL_error(L, "%d bytes at once, the most is 1048576", int(n));
    return uint32_t(n);
}

int MemBytes(lua_State* L) {
    uint32_t n = Length(L, 2), va = Memory(L, 1, n);
    lua_pushlstring(L, reinterpret_cast<const char*>(kernel::g_base + va), n);
    return 1;
}

int MemSetBytes(lua_State* L) {
    size_t n = 0;
    const char* s = luaL_checklstring(L, 2, &n);
    if (n > 0x100000) return luaL_error(L, "more than 1048576 bytes at once");
    uint32_t va = MemoryToWrite(L, 1, uint32_t(n));
    std::memcpy(kernel::g_base + va, s, n);
    return 0;
}

int MemText(lua_State* L) {
    uint32_t va = Whole(L, 1), most = lua_isnoneornil(L, 2) ? 256 : Length(L, 2);
    std::string s;
    for (uint32_t i = 0; i < most; i++) {
        if (!mem::IsCommitted(va + i)) break;
        char c = char(kernel::G<uint8_t>(va + i));
        if (!c) break;
        s += c;
    }
    lua_pushlstring(L, s.data(), s.size());
    return 1;
}

int MemValid(lua_State* L) {
    uint32_t va = Whole(L, 1), n = lua_isnoneornil(L, 2) ? 1 : std::max<uint32_t>(1, Length(L, 2));
    bool ok = uint64_t(va) + n <= (1ull << 32);
    for (uint64_t p = va & ~(mem::kPage - 1); ok && p < uint64_t(va) + n; p += mem::kPage) ok = mem::IsCommitted(uint32_t(p));
    lua_pushboolean(L, ok);
    return 1;
}

// memory of its own in the game's space, zeroed. The game may keep pointers to it, so it is never given back: a script
// started again gets the same blocks in the same order
int MemAlloc(lua_State* L) {
    Mod& m = Self(L);
    uint32_t n = std::max<uint32_t>(16, Length(L, 1)), all = n;
    if (m.next_block < m.blocks.size() && m.blocks[m.next_block].second >= n) {
        uint32_t va = m.blocks[m.next_block++].first;
        std::memset(kernel::g_base + va, 0, n);
        lua_pushinteger(L, va);
        return 1;
    }
    for (auto& b : m.blocks) all += b.second;
    if (all > kMaxGuestMemory) return luaL_error(L, "mem.alloc: more than 1048576 bytes for one mod");
    uint32_t va = mem::AllocSystem(n);
    if (!va) return luaL_error(L, "mem.alloc: no memory left");
    m.blocks.insert(m.blocks.begin() + ptrdiff_t(m.next_block++), {va, n});
    lua_pushinteger(L, va);
    return 1;
}

const luaL_Reg kMem[] = {
    {"u8", Read<uint8_t>}, {"u16", Read<uint16_t>}, {"u32", Read<uint32_t>}, {"i8", Read<int8_t>}, {"i16", Read<int16_t>},
    {"i32", Read<int32_t>}, {"f32", Read<float>}, {"set_u8", Write<uint8_t>}, {"set_u16", Write<uint16_t>},
    {"set_u32", Write<uint32_t>}, {"set_f32", Write<float>}, {"bytes", MemBytes}, {"set_bytes", MemSetBytes},
    {"text", MemText}, {"valid", MemValid}, {"alloc", MemAlloc}, {nullptr, nullptr}};

// Cheat Engine's names for the same
const luaL_Reg kCheatEngine[] = {
    {"readByte", Read<uint8_t>}, {"readSmallInteger", Read<uint16_t>}, {"readInteger", Read<uint32_t>},
    {"readPointer", Read<uint32_t>}, {"readFloat", Read<float>}, {"writeByte", Write<uint8_t>},
    {"writeSmallInteger", Write<uint16_t>}, {"writeInteger", Write<uint32_t>}, {"writePointer", Write<uint32_t>},
    {"writeFloat", Write<float>}, {nullptr, nullptr}};

// the registers in a hook. offset into X86Context, or a kind of its own
struct Register {
    const char* name;
    enum { R32, R16, R8, Flag, Xmm, St, At } kind;
    uint32_t offset;
};
#define DW3_REG(r) uint32_t(offsetof(X86Context, r))
const Register kRegisters[] = {
    {"eax", Register::R32, DW3_REG(eax)}, {"ecx", Register::R32, DW3_REG(ecx)}, {"edx", Register::R32, DW3_REG(edx)},
    {"ebx", Register::R32, DW3_REG(ebx)}, {"esp", Register::R32, DW3_REG(esp)}, {"ebp", Register::R32, DW3_REG(ebp)},
    {"esi", Register::R32, DW3_REG(esi)}, {"edi", Register::R32, DW3_REG(edi)}, {"ax", Register::R16, DW3_REG(eax)},
    {"cx", Register::R16, DW3_REG(ecx)}, {"dx", Register::R16, DW3_REG(edx)}, {"bx", Register::R16, DW3_REG(ebx)},
    {"bp", Register::R16, DW3_REG(ebp)}, {"si", Register::R16, DW3_REG(esi)}, {"di", Register::R16, DW3_REG(edi)},
    {"al", Register::R8, DW3_REG(eax)}, {"cl", Register::R8, DW3_REG(ecx)}, {"dl", Register::R8, DW3_REG(edx)},
    {"bl", Register::R8, DW3_REG(ebx)}, {"ah", Register::R8, DW3_REG(eax) + 1}, {"ch", Register::R8, DW3_REG(ecx) + 1},
    {"dh", Register::R8, DW3_REG(edx) + 1}, {"bh", Register::R8, DW3_REG(ebx) + 1}, {"cf", Register::Flag, DW3_REG(cf)},
    {"zf", Register::Flag, DW3_REG(zf)}, {"sf", Register::Flag, DW3_REG(sf)}, {"of", Register::Flag, DW3_REG(of)},
    {"xmm0", Register::Xmm, 0}, {"xmm1", Register::Xmm, 1}, {"xmm2", Register::Xmm, 2}, {"xmm3", Register::Xmm, 3},
    {"xmm4", Register::Xmm, 4}, {"xmm5", Register::Xmm, 5}, {"xmm6", Register::Xmm, 6}, {"xmm7", Register::Xmm, 7},
    {"st0", Register::St, 0}, {"st1", Register::St, 1}, {"st2", Register::St, 2}, {"st3", Register::St, 3},
    {"st4", Register::St, 4}, {"st5", Register::St, 5}, {"st6", Register::St, 6}, {"st7", Register::St, 7},
    {"at", Register::At, 0}};
#undef DW3_REG

// upvalue 1: name -> index in kRegisters
const Register& RegisterNamed(lua_State* L, X86Context*& ctx) {
    ctx = Self(L).ctx;
    if (!ctx) luaL_error(L, "cpu holds the registers only while its hook runs");
    lua_pushvalue(L, 2);
    lua_rawget(L, lua_upvalueindex(1));
    if (!lua_isinteger(L, -1)) luaL_error(L, "cpu has no register '%s'", lua_isstring(L, 2) ? lua_tostring(L, 2) : "?");
    const Register& r = kRegisters[lua_tointeger(L, -1)];
    lua_pop(L, 1);
    return r;
}

int CpuGet(lua_State* L) {
    X86Context* ctx;
    const Register& r = RegisterNamed(L, ctx);
    const uint8_t* p = reinterpret_cast<const uint8_t*>(ctx) + r.offset;
    switch (r.kind) {
        case Register::R32: lua_pushinteger(L, *reinterpret_cast<const uint32_t*>(p)); break;
        case Register::R16: lua_pushinteger(L, *reinterpret_cast<const uint16_t*>(p)); break;
        case Register::R8: lua_pushinteger(L, *p); break;
        case Register::Flag: lua_pushboolean(L, *reinterpret_cast<const uint32_t*>(p) != 0); break;
        case Register::Xmm: lua_pushnumber(L, ctx->xmm[r.offset].f[0]); break;
        case Register::St: lua_pushnumber(L, ctx->st[(ctx->top + r.offset) & 7]); break;
        case Register::At: lua_pushinteger(L, Self(L).at); break;
    }
    return 1;
}

int CpuSet(lua_State* L) {
    X86Context* ctx;
    const Register& r = RegisterNamed(L, ctx);
    uint8_t* p = reinterpret_cast<uint8_t*>(ctx) + r.offset;
    if (r.kind == Register::At || (r.kind == Register::R32 && r.offset == offsetof(X86Context, esp)))
        return luaL_error(L, "cpu.%s can't be changed", r.name);
    switch (r.kind) {
        case Register::R32: *reinterpret_cast<uint32_t*>(p) = Whole(L, 3); break;
        case Register::R16: *reinterpret_cast<uint16_t*>(p) = uint16_t(Whole(L, 3)); break;
        case Register::R8: *p = uint8_t(Whole(L, 3)); break;
        case Register::Flag: *reinterpret_cast<uint32_t*>(p) = lua_isinteger(L, 3) ? lua_tointeger(L, 3) != 0 : lua_toboolean(L, 3); break;
        case Register::Xmm: ctx->xmm[r.offset].f[0] = float(luaL_checknumber(L, 3)); break;
        case Register::St: ctx->st[(ctx->top + r.offset) & 7] = luaL_checknumber(L, 3); break;
        default: break;
    }
    return 0;
}

int Ref(lua_State* L, int i) {
    luaL_checktype(L, i, LUA_TFUNCTION);
    lua_pushvalue(L, i);
    return luaL_ref(L, LUA_REGISTRYINDEX);
}

int GameHook(lua_State* L) {
    Mod& m = Self(L);
    uint32_t at = Whole(L, 1);
    for (auto& h : m.hooks)
        if (h->at == at) {
            int fn = Ref(L, 2), old = h->fn.exchange(fn);
            luaL_unref(L, LUA_REGISTRYINDEX, old);
            return 0;
        }
    return luaL_error(L, "mod.toml has no [[hook]] at %s", Hex(at).c_str());
}

int GameOn(lua_State* L) {
    std::string name = luaL_checkstring(L, 1);
    static const std::set<std::string> known{"frame", "battle_start", "battle_frame", "battle_end", "off"};
    if (!known.count(name)) return luaL_error(L, "no event '%s' (frame, battle_start, battle_frame, battle_end, off)", name.c_str());
    std::vector<int>& all = Self(L).events[name];
    if (all.size() >= 256) return luaL_error(L, "more than 256 functions for '%s'", name.c_str());
    all.push_back(Ref(L, 2));
    return 0;
}

int AddTimer(lua_State* L, bool again) {
    Mod& m = Self(L);
    lua_Number ms = luaL_checknumber(L, 1);
    if (!(ms >= 0 && ms <= 86400000)) return luaL_error(L, "a time in milliseconds, a day at most");
    if (m.timers.size() >= 256) return luaL_error(L, "more than 256 timers");
    auto wait = std::chrono::milliseconds(int64_t(ms));
    Timer t{m.next_timer++, Ref(L, 2), Clock::now() + wait, again ? std::max(wait, std::chrono::milliseconds(1)) : std::chrono::milliseconds(0)};
    m.timers.push_back(t);
    lua_pushinteger(L, t.id);
    return 1;
}
int GameEvery(lua_State* L) { return AddTimer(L, true); }
int GameAfter(lua_State* L) { return AddTimer(L, false); }

int GameCancel(lua_State* L) {
    Mod& m = Self(L);
    lua_Integer id = luaL_checkinteger(L, 1);
    for (auto it = m.timers.begin(); it != m.timers.end(); ++it)
        if (it->id == id) {
            luaL_unref(L, LUA_REGISTRYINDEX, it->fn);
            m.timers.erase(it);
            break;
        }
    return 0;
}

int GameInBattle(lua_State* L) {
    lua_pushboolean(L, InBattle());
    return 1;
}

// the player's unit in battle (player 1 or 2), nil without one
int GamePlayer(lua_State* L) {
    lua_Integer p = luaL_optinteger(L, 1, 1);
    if (p < 1 || p > 2) return luaL_error(L, "player 1 or 2");
    uint32_t unit = InBattle() ? kernel::R32(0x5428D8 + 0x60 * uint32_t(p - 1)) : 0;
    if (unit && mem::IsCommitted(unit)) lua_pushinteger(L, unit);
    else lua_pushnil(L);
    return 1;
}

// the address of a label in the mod's own assembly, for what script and patches share
int GameLabel(lua_State* L) {
    Mod& m = Self(L);
    const char* name = luaL_checkstring(L, 1);
    auto it = m.block.labels.find(name);
    if (it == m.block.labels.end() || !m.code_at) return luaL_error(L, "no label '%s' in the mod's assembly", name);
    lua_pushinteger(L, lua_Integer(m.code_at + it->second));
    return 1;
}

const luaL_Reg kGameApi[] = {{"label", GameLabel}, {"hook", GameHook}, {"on", GameOn}, {"every", GameEvery}, {"after", GameAfter}, {"cancel", GameCancel},
                             {"in_battle", GameInBattle}, {"player", GamePlayer}, {nullptr, nullptr}};

int OptionGet(lua_State* L) {
    const char* key = luaL_checkstring(L, 2);
    for (auto& o : Self(L).options)
        if (o->key == key) {
            double v = o->value;
            if (o->kind == Option::Kind::Switch) lua_pushboolean(L, v != 0);
            else if (o->kind == Option::Kind::Number) lua_pushnumber(L, v);
            else lua_pushinteger(L, lua_Integer(std::llround(v)));
            return 1;
        }
    return luaL_error(L, "mod.toml has no option '%s'", key);
}
int OptionSet(lua_State* L) { return luaL_error(L, "options are the player's to set (F2)"); }

int SharedGet(lua_State* L) {
    std::string key = luaL_checkstring(L, 2);
    std::lock_guard<std::mutex> g(g_shared_lock);
    auto it = g_shared.find(key);
    if (it == g_shared.end()) lua_pushnil(L);
    else if (auto i = std::get_if<lua_Integer>(&it->second)) lua_pushinteger(L, *i);
    else if (auto n = std::get_if<lua_Number>(&it->second)) lua_pushnumber(L, *n);
    else if (auto b = std::get_if<bool>(&it->second)) lua_pushboolean(L, *b);
    else lua_pushlstring(L, std::get<std::string>(it->second).data(), std::get<std::string>(it->second).size());
    return 1;
}
int SharedSet(lua_State* L) {
    std::string key = luaL_checkstring(L, 2);
    Shared v;
    if (lua_isnil(L, 3)) {
        std::lock_guard<std::mutex> g(g_shared_lock);
        g_shared.erase(key);
        return 0;
    }
    if (lua_isinteger(L, 3)) v = lua_tointeger(L, 3);
    else if (lua_type(L, 3) == LUA_TNUMBER) v = lua_tonumber(L, 3);
    else if (lua_isboolean(L, 3)) v = lua_toboolean(L, 3) != 0;
    else if (lua_type(L, 3) == LUA_TSTRING) {
        size_t n = 0;
        const char* s = lua_tolstring(L, 3, &n);
        if (n > 4096) return luaL_error(L, "shared: text up to 4096 letters");
        v = std::string(s, n);
    } else return luaL_error(L, "shared holds numbers, text, true and false");
    {
        std::lock_guard<std::mutex> g(g_shared_lock);
        if (g_shared.size() < 4096 || g_shared.count(key)) {
            g_shared[key] = v;
            return 0;
        }
    }
    return luaL_error(L, "shared is full");
}

int Print(lua_State* L) {
    Mod& m = Self(L);
    if (m.prints > kMaxPrints) return 0;
    std::string line;
    for (int i = 1, n = lua_gettop(L); i <= n; i++) {
        size_t len = 0;
        const char* s = luaL_tolstring(L, i, &len);
        if (i > 1) line += '\t';
        line.append(s, std::min<size_t>(len, 1000));
        lua_pop(L, 1);
    }
    LOGR("code mods: [%s] %s", m.folder.c_str(), line.c_str());
    if (++m.prints > kMaxPrints) LOGR("code mods: [%s] %d lines printed, no more until it starts again", m.folder.c_str(), kMaxPrints);
    return 0;
}

// another .lua file of the mod's own folder, run once: require "tables" for tables.lua
int Require(lua_State* L) {
    std::string name = luaL_checkstring(L, 1);
    if (!Identifier(name)) return luaL_error(L, "require: the name of a .lua file in the mod's folder, without .lua");
    lua_getfield(L, LUA_REGISTRYINDEX, "dw3_loaded");
    if (lua_getfield(L, -1, name.c_str()) != LUA_TNIL) return 1;
    lua_pop(L, 1);
    fs::path file = Self(L).dir / (name + ".lua");
    std::error_code ec;
    if (!fs::exists(file, ec)) return luaL_error(L, "require: no %s.lua in the mod's folder", name.c_str());
    std::string text = ReadAll(file), chunk = "@" + name + ".lua";
    if (luaL_loadbufferx(L, text.data(), text.size(), chunk.c_str(), "t")) return lua_error(L);
    lua_call(L, 0, 1);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        lua_pushboolean(L, 1);
    }
    lua_pushvalue(L, -1);
    lua_setfield(L, -3, name.c_str());
    return 1;
}

// a table whose fields are read and set through get and set
void PushProxy(lua_State* L, lua_CFunction get, lua_CFunction set) {
    lua_newtable(L);
    lua_newtable(L);
    lua_pushcfunction(L, get);
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, set);
    lua_setfield(L, -2, "__newindex");
    lua_pushliteral(L, "locked");
    lua_setfield(L, -2, "__metatable");
    lua_setmetatable(L, -2);
}

// everything a script sees, under a pcall of its own: running out of memory here is an error like any other
int OpenAll(lua_State* L) {
    const luaL_Reg libs[] = {{LUA_GNAME, luaopen_base}, {LUA_TABLIBNAME, luaopen_table}, {LUA_STRLIBNAME, luaopen_string},
                             {LUA_MATHLIBNAME, luaopen_math}, {LUA_UTF8LIBNAME, luaopen_utf8}, {LUA_COLIBNAME, luaopen_coroutine}};
    for (const luaL_Reg& l : libs) {
        luaL_requiref(L, l.name, l.func, 1);
        lua_pop(L, 1);
    }
    for (const char* gone : {"dofile", "loadfile", "load"}) {
        lua_pushnil(L);
        lua_setglobal(L, gone);
    }
    lua_getglobal(L, LUA_STRLIBNAME);
    lua_pushnil(L);
    lua_setfield(L, -2, "dump");
    lua_pop(L, 1);
    lua_register(L, "print", Print);
    lua_register(L, "require", Require);
    lua_newtable(L);
    lua_setfield(L, LUA_REGISTRYINDEX, "dw3_loaded");

    lua_newtable(L);
    luaL_setfuncs(L, kMem, 0);
    lua_setglobal(L, "mem");
    lua_pushglobaltable(L);
    luaL_setfuncs(L, kCheatEngine, 0);
    lua_pop(L, 1);
    lua_newtable(L);
    luaL_setfuncs(L, kGameApi, 0);
    lua_pushinteger(L, kApi);
    lua_setfield(L, -2, "api");
    lua_pushboolean(L, XlInstalled());
    lua_setfield(L, -2, "xl");
    lua_setglobal(L, "game");
    PushProxy(L, OptionGet, OptionSet);
    lua_setglobal(L, "options");
    PushProxy(L, SharedGet, SharedSet);
    lua_setglobal(L, "shared");

    // the registers: one object, handed to every hook
    lua_newuserdatauv(L, 0, 0);
    lua_newtable(L);
    lua_newtable(L);
    for (size_t i = 0; i < std::size(kRegisters); i++) {
        lua_pushinteger(L, lua_Integer(i));
        lua_setfield(L, -2, kRegisters[i].name);
    }
    lua_pushvalue(L, -1);
    lua_pushcclosure(L, CpuGet, 1);
    lua_setfield(L, -3, "__index");
    lua_pushcclosure(L, CpuSet, 1);
    lua_setfield(L, -2, "__newindex");
    lua_pushliteral(L, "locked");
    lua_setfield(L, -2, "__metatable");
    lua_setmetatable(L, -2);
    Self(L).cpu = luaL_ref(L, LUA_REGISTRYINDEX);
    return 0;
}

// ---- running them (Mod::lock held) ----

int Traceback(lua_State* L) {
    const char* e = lua_tostring(L, 1);
    luaL_traceback(L, L, e ? e : "an error that is no text", 1);
    return 1;
}

bool Call(Mod& m, int args, int results, int ms) {
    lua_State* L = m.lua;
    int at = lua_gettop(L) - args;
    lua_pushcfunction(L, Traceback);
    lua_insert(L, at);
    m.deadline = Clock::now() + std::chrono::milliseconds(ms);
    lua_sethook(L, CountSteps, LUA_MASKCOUNT, 10000);
    int status = lua_pcall(L, args, results, at);
    lua_remove(L, at);
    return status == LUA_OK;
}

void Close(Mod& m) {
    m.running = false;
    for (auto& h : m.hooks) h->fn = LUA_NOREF;
    m.events.clear();
    m.timers.clear();
    if (m.lua) lua_close(m.lua);
    m.lua = nullptr;
}

// the script failed, its error on the stack: off for now, the player's choice stays
void Fail(Mod& m) {
    const char* e = lua_tostring(m.lua, -1);
    std::string text = e ? e : "unknown error";
    LOGR("code mods: %s (%s) stopped: %s", m.name.c_str(), m.folder.c_str(), text.c_str());
    m.Error(text.substr(0, text.find('\n')));
    m.want = false;
    Close(m);
}

void Fire(Mod& m, const char* event) {
    auto it = m.events.find(event);
    if (it == m.events.end()) return;
    for (size_t i = 0, n = it->second.size(); i < n; i++) {   // (one added meanwhile: from the next time on)
        lua_rawgeti(m.lua, LUA_REGISTRYINDEX, it->second[i]);
        if (!Call(m, 0, 0, kCallMs)) return Fail(m);
    }
}

void Stop(Mod& m, bool tell) {
    if (!m.lua && !m.running) return;
    if (auto it = m.events.find("off"); tell && m.lua && it != m.events.end())
        for (int fn : std::vector<int>(it->second)) {
            lua_rawgeti(m.lua, LUA_REGISTRYINDEX, fn);
            if (Call(m, 0, 0, kCallMs)) continue;
            const char* e = lua_tostring(m.lua, -1);
            LOGR("code mods: %s (%s), turning off: %s", m.name.c_str(), m.folder.c_str(), e ? e : "error");
            break;
        }
    LOGR("code mods: %s (%s) off", m.name.c_str(), m.folder.c_str());
    Close(m);
}

// the options where the patches read them: opt_<key>, a whole number or a 32 bit float
void PutOptions(Mod& m) {
    if (m.patches.empty()) return;
    for (auto& o : m.options) {
        auto it = m.block.labels.find("opt_" + o->key);
        if (it == m.block.labels.end()) continue;
        uint32_t v;
        if (o->kind == Option::Kind::Number) {
            float f = float(o->value);
            std::memcpy(&v, &f, 4);
        } else {
            v = uint32_t(int32_t(std::llround(o->value)));
        }
        std::memcpy(kernel::g_base + m.code_at + it->second, &v, 4);
    }
}

// another mod that is on and changes the same instructions, empty without one
std::string Clash(const Mod& m) {
    for (auto& o : g_mods) {
        if (o.get() == &m || !o->running) continue;
        auto with = [&](uint32_t va) { return "It changes the same code as " + o->name + " (at " + Hex(va) + "). Turn that one off first"; };
        for (auto& p : m.patches) {
            for (auto& q : o->patches)
                if (Overlap(*p, *q)) return with(p->at);
            for (auto& h : o->hooks)
                if (Hides(*p, *h)) return with(h->at);
        }
        for (auto& q : o->patches)
            for (auto& h : m.hooks)
                if (Hides(*q, *h)) return with(h->at);
    }
    return {};
}

void Start(Mod& m) {
    Stop(m, true);
    if (std::string clash = Clash(m); !clash.empty()) {
        LOGR("code mods: %s (%s) not turned on: %s", m.name.c_str(), m.folder.c_str(), clash.c_str());
        m.Error(clash);
        m.want = false;
        return;
    }
    if (!m.patches.empty() && !(g_code_ready && m.code_at)) {
        m.Error("Its code is not in the game: start the game again");
        m.want = false;
        return;
    }
    m.memory = 0;
    m.prints = 0;
    m.next_block = 0;
    m.Error("");
    kernel::ConfinePaths();
    if (!m.patches.empty()) {   // its data as in the file each time it starts
        std::vector<uint8_t> code = m.block.At(m.code_at);
        std::memcpy(kernel::g_base + m.code_at, code.data(), code.size());
        PutOptions(m);
    }
    auto started = [&] {
        LOGR("code mods: %s%s%s (%s) by %s on, %zu hooks, %zu patches", m.name.c_str(), m.version.empty() ? "" : " ", m.version.c_str(), m.folder.c_str(),
             m.author.c_str(), m.hooks.size(), m.patches.size());
        m.running = true;
    };
    if (!m.script) return started();
    m.lua = lua_newstate(Alloc, &m);
    if (!m.lua) return;
    *static_cast<Mod**>(lua_getextraspace(m.lua)) = &m;
    lua_pushcfunction(m.lua, OpenAll);
    if (!Call(m, 0, 0, kStartMs)) return Fail(m);
    std::string text = ReadAll(m.dir / "main.lua");
    if (luaL_loadbufferx(m.lua, text.data(), text.size(), "@main.lua", "t") || !Call(m, 0, 0, kStartMs)) return Fail(m);
    for (auto& h : m.hooks)
        if (h->fn == LUA_NOREF) LOGR("code mods: [%s] mod.toml has a [[hook]] at %s that main.lua never uses", m.folder.c_str(), Hex(h->at).c_str());
    started();
}

void Timers(Mod& m) {
    Clock::time_point now = Clock::now();
    std::vector<int> due;
    for (const Timer& t : m.timers)
        if (t.next <= now) due.push_back(t.id);
    for (int id : due) {   // (a timer's function may add and cancel timers)
        auto it = std::find_if(m.timers.begin(), m.timers.end(), [&](const Timer& t) { return t.id == id; });
        if (it == m.timers.end()) continue;
        lua_rawgeti(m.lua, LUA_REGISTRYINDEX, it->fn);
        if (it->every.count()) {
            it->next += it->every;   // on its beat; no catching up after a pause
            if (it->next <= now) it->next = now + it->every;
        } else {
            luaL_unref(m.lua, LUA_REGISTRYINDEX, it->fn);
            m.timers.erase(it);
        }
        if (!Call(m, 0, 0, kCallMs)) return Fail(m);
    }
}

void FireAll(const char* event) {
    for (auto& m : g_mods) {
        if (!m->running) continue;
        std::lock_guard<std::mutex> g(m->lock);
        if (m->lua) Fire(*m, event);
    }
}

bool RunHook(X86Context& ctx, uint32_t number) {
    if (number >= g_slots.size()) return false;
    Mod& m = *g_slots[number].mod;
    if (!m.running) return false;
    if (CodePatch* p = g_slots[number].patch) {   // on: to the patch's code
        p->count.fetch_add(1, std::memory_order_relaxed);
        return true;
    }
    Hook& h = *g_slots[number].hook;
    std::lock_guard<std::mutex> g(m.lock);
    int fn = h.fn;
    if (!m.lua || fn == LUA_NOREF) return false;
    h.count++;
    lua_rawgeti(m.lua, LUA_REGISTRYINDEX, fn);
    lua_rawgeti(m.lua, LUA_REGISTRYINDEX, m.cpu);
    m.ctx = &ctx;
    m.at = h.at;
    bool ok = Call(m, 1, 1, kCallMs);
    m.ctx = nullptr;
    if (!ok) {
        Fail(m);
        return false;
    }
    bool jump = lua_toboolean(m.lua, -1);
    lua_pop(m.lua, 1);
    return jump;
}

bool AnyOn() {
    return std::any_of(g_mods.begin(), g_mods.end(), [](auto& m) { return m->on; });
}

}  // namespace

// ---- the game's side ----

void CodeModsInit() {
    std::error_code ec;
    for (auto& e : fs::directory_iterator(ModsDir(), ec)) {
        if (!e.is_directory(ec) || !IsCodeMod(e.path())) continue;
        auto m = std::make_unique<Mod>();
        m->dir = e.path();
        m->folder = e.path().filename().string();
        ReadMod(*m);
        if (!m->refused.empty()) LOGR("code mods: %s can't be used: %s", m->folder.c_str(), m->refused.c_str());
        g_mods.push_back(std::move(m));
    }
    std::sort(g_mods.begin(), g_mods.end(), [](auto& a, auto& b) {
        return a->priority != b->priority ? a->priority > b->priority : Lower(a->folder) < Lower(b->folder);
    });
    ReadChoices();
    if (g_mods.empty()) return;
    // the last start with code mods on never got to its 600th picture
    if (AnyOn() && fs::exists(MarkerFile(), ec)) {
        int answer = MessageBoxW(nullptr,
                                 L"The game didn't get past its start last time, with code mods on.\n\n"
                                 L"Start with the code mods off? You can turn them on again in the Mods window (F2).",
                                 app::kGame.title, MB_YESNO | MB_ICONQUESTION);
        if (answer == IDYES) {
            for (auto& m : g_mods) m->on = false;
            SaveChoices();
            g_notice = "All off: the game didn't get past its last start with them.";
            LOGR("code mods: all off, the last start with them didn't get through");
        }
    }
    fs::remove(MarkerFile(), ec);
}

namespace {

// off, and to be allowed again: it can't work as it is
void TakeOut(Mod& m, const std::string& why) {
    m.Error(why);
    m.on = false;
    m.allowed.clear();
    LOGR("code mods: %s taken out: %s", m.folder.c_str(), why.c_str());
    SaveChoices();
}

// a mod's patches checked against the game's program and assembled; false: it can't be used this start
bool Prepare(Mod& m, const xbe::Image& game, std::set<std::string>& kept) {
    for (auto& p : m.patches) {
        std::vector<uint8_t> there;
        for (uint32_t i = 0; i < p->expect.size(); i++) {
            int64_t o = game.Offset(p->at + i);
            if (o < 0 || size_t(o) >= game.file.size()) break;
            there.push_back(game.file[size_t(o)]);
        }
        if (there != p->expect) {
            TakeOut(m, there.size() < p->expect.size() ? "The patch at " + Hex(p->at) + ": the game has no code there"
                                                       : "The patch at " + Hex(p->at) + " expects " + HexBytes(p->expect.data(), p->expect.size()) +
                                                             ", the game has " + HexBytes(there.data(), there.size()));
            return false;
        }
    }
    std::vector<CodeOption> options;
    for (auto& o : m.options) options.push_back({o->key, o->kind == Option::Kind::Number});
    std::string source, error;
    bool no_compiler = false;
    if (!PatchSource(m.patches, options, source, error) ||
        !AssemblePatches(source, ModsDir() / ".code_mods", app::ExeDir() / "compiler" / "clang.exe", m.patches, m.block, no_compiler, error)) {
        if (!no_compiler) TakeOut(m, error);   // (else CodeModsLoaded says what is missing)
        return false;
    }
    kept.insert(app::Sha1(std::vector<uint8_t>(source.begin(), source.end())) + ".obj");
    uint32_t size = (uint32_t(m.block.bytes.size()) + 15) & ~15u;
    if (g_code_size + size > kMaxCode) {
        TakeOut(m, "The code mods' patches together are too big");
        return false;
    }
    m.code_at = kCodeAt + g_code_size;
    g_code_size += size;
    return true;
}

}  // namespace

bool CodeModRunning(const char* folder) {
    for (auto& m : g_mods)
        if (m->running && m->folder == folder) return true;
    return false;
}

// has a script or [[patch]]es (data_mods.cpp: one with neither is a data mod)
bool IsCodeMod(const fs::path& dir) {
    std::error_code ec;
    if (!fs::exists(dir / "mod.toml", ec)) return false;
    if (fs::exists(dir / "main.lua", ec)) return true;
    try {
        return toml::parse_file((dir / "mod.toml").string()).contains("patch");
    } catch (const toml::parse_error&) {
        return ReadAll(dir / "mod.toml").find("[[patch]]") != std::string::npos;
    }
}

// The hooks and patches of every mod the player has turned on once, on or off now: so the switch needs no build
std::string CodeModHooks(const std::vector<uint8_t>& xbe) {
    g_slots.clear();
    g_code_size = 0;
    std::string text, code;
    xbe::Image game;
    std::string bad;
    bool parsed = false;
    std::set<std::string> kept;
    for (auto& m : g_mods) {
        m->built = false;
        m->code_at = 0;
        if (g_no_hooks || !m->Allowed()) continue;
        if (!m->patches.empty()) {
            if (!parsed && !(parsed = game.Parse(xbe, bad))) continue;
            if (!Prepare(*m, game, kept)) continue;
            std::vector<uint8_t> bytes = m->block.At(m->code_at);
            bytes.resize((bytes.size() + 15) & ~size_t(15), 0x90);
            for (uint8_t b : bytes) {
                code += "0123456789ABCDEF"[b >> 4];
                code += "0123456789ABCDEF"[b & 15];
            }
        }
        m->built = true;
    }
    std::error_code ec;   // what earlier starts assembled and no mod uses now
    if (!g_no_hooks)
        for (auto& e : fs::directory_iterator(ModsDir() / ".code_mods", ec))
            if (e.path().extension() == ".obj" && !kept.count(e.path().filename().string())) fs::remove(e.path(), ec);
    if (!code.empty()) text += "[mod_code]\nat = " + Hex(kCodeAt) + "\nbytes = \"" + code + "\"\n";
    for (auto& m : g_mods) {   // the scripts' hooks before the patches: at one address the script still gets its turn
        if (!m->built) continue;
        for (auto& h : m->hooks) {
            // numbers alone from the mod's file, nothing it wrote goes into the config
            text += "[[hook]]\nat = " + Hex(h->at) + "\ncall = \"" + (h->skips ? "Dw3ModSkip" : "Dw3ModHook") +
                    "\"\narg = " + std::to_string(g_slots.size()) + "\n";
            if (h->after) text += "after = true\n";
            if (h->skips) text += "on_true = " + (h->ret ? std::string("\"ret\"") : Hex(h->to)) + "\n";
            g_slots.push_back({m.get(), h.get(), nullptr});
        }
    }
    for (auto& m : g_mods) {
        if (!m->built) continue;
        for (auto& p : m->patches) {
            text += "[[hook]]\nat = " + Hex(p->at) + "\ncall = \"Dw3ModSkip\"\narg = " + std::to_string(g_slots.size()) +
                    "\nsize = " + std::to_string(p->expect.size()) + "\non_true = " + Hex(m->code_at + p->code) + "\n";
            if (!p->bytes.empty()) text += "in_place = true\n";
            g_slots.push_back({m.get(), nullptr, p.get()});
        }
    }
    return text;
}

// log: "[[hook]] Dw3ModSkip at 000B0C04 #2 in sub_000B0BD0: jump target is not an instruction of the function"
void CodeModHooksFailed(const std::string& log) {
    if (log.empty()) {
        g_no_hooks = true;
        LOGR("code mods: the game code can't be built again (compiler files deleted?), code mods with new hooks stay off");
        return;
    }
    std::istringstream lines(log);
    bool found = false;
    for (std::string line; std::getline(lines, line);) {
        size_t k = line.find("] Dw3Mod"), at = k == std::string::npos ? k : line.find(" at ", k);
        if (at == std::string::npos) continue;
        uint32_t va = uint32_t(std::strtoul(line.c_str() + at + 4, nullptr, 16));
        size_t colon = line.find(": ", at);
        std::string why = colon == std::string::npos ? std::string("not usable") : line.substr(colon + 2);
        while (!why.empty() && std::isspace(uint8_t(why.back()))) why.pop_back();
        size_t mark = line.find('#', at);
        if (mark == std::string::npos || (colon != std::string::npos && mark > colon)) continue;
        size_t number = std::strtoul(line.c_str() + mark + 1, nullptr, 10);
        if (number >= g_slots.size() || !g_slots[number].mod->Allowed()) continue;
        found = true;
        TakeOut(*g_slots[number].mod, (g_slots[number].patch ? "The patch at " : "The hook at ") + Hex(va) + ": " + why);
    }
    if (!found)
        for (auto& m : g_mods)
            if (m->Allowed() && m->built && m->NeedsBuild()) TakeOut(*m, "The game's code could not be built with this mod (logs\\compile.log)");
}

void CodeModsLoaded() {
    g_image_ready = true;
    if (g_code_size) {
        uint32_t base = kCodeAt, size = g_code_size;
        uint32_t status = mem::AllocateVirtual(base, size, mem::kMemReserve | mem::kMemCommit, 0x40);   // PAGE_EXECUTE_READWRITE
        g_code_ready = !status && base == kCodeAt;
        LOGR("code mods: %u bytes of patches at %s%s", g_code_size, Hex(kCodeAt).c_str(), g_code_ready ? "" : ", no room for them");
    }
    if (AnyOn()) {
        std::ofstream(MarkerFile()) << "code mods starting\n";
        g_marker = true;
    }
    for (auto& m : g_mods) {
        if (!m->on || (m->requires_xl && !XlInstalled())) continue;
        if (!m->built && m->NeedsBuild()) {
            m->Error("It needs the compiler folder: extract the release zip into the game's folder again");
            continue;
        }
        std::lock_guard<std::mutex> g(m->lock);
        m->want = true;
        Start(*m);
    }
}

void CodeModsFrame(X86Context&) {
    if (g_mods.empty()) return;
    if (g_marker && ++g_frames >= kStartedFrames) {
        std::error_code ec;
        fs::remove(MarkerFile(), ec);
        g_marker = false;
    }
    for (auto& m : g_mods) {
        bool again = m->reload.exchange(false), want = m->want;
        if (!again && want == m->running && !want) continue;
        std::lock_guard<std::mutex> g(m->lock);
        if (want && (again || !m->running)) Start(*m);
        else if (!want) Stop(*m, true);
        if (m->running) PutOptions(*m);
        if (m->lua) Timers(*m);
        if (m->lua) Fire(*m, "frame");
    }
}

void CodeModsBattleFrame() {
    if (g_mods.empty()) return;
    if (!g_battle) {
        g_battle = true;
        FireAll("battle_start");
    }
    FireAll("battle_frame");
}

void CodeModsBattleEnd() {
    if (!g_battle) return;
    g_battle = false;
    FireAll("battle_end");
}

// ---- the Mods window's tab ----

namespace {

Mod* g_asking = nullptr;
std::string g_ask_error;

// a mod's files read again while the game runs, for its author: the same hooks, or it waits for the next start
void ReadAgain(Mod& m) {
    Mod now;
    now.dir = m.dir;
    now.folder = m.folder;
    ReadMod(now);
    if (!now.refused.empty()) return m.Error(now.refused);
    auto same = [&] {
        if (now.hooks.size() != m.hooks.size()) return false;
        for (size_t i = 0; i < m.hooks.size(); i++) {
            const Hook &a = *m.hooks[i], &b = *now.hooks[i];
            if (a.at != b.at || a.to != b.to || a.skips != b.skips || a.ret != b.ret || a.after != b.after) return false;
        }
        if (now.patches.size() != m.patches.size()) return false;
        for (size_t i = 0; i < m.patches.size(); i++) {
            const CodePatch &a = *m.patches[i], &b = *now.patches[i];
            if (a.at != b.at || a.expect != b.expect || a.bytes != b.bytes || a.text != b.text) return false;
        }
        if (now.options.size() != m.options.size()) return false;
        for (size_t i = 0; i < m.options.size(); i++) {
            const Option &a = *m.options[i], &b = *now.options[i];
            if (a.key != b.key || a.kind != b.kind || a.min != b.min || a.max != b.max || a.standard != b.standard) return false;
        }
        return m.built || !m.NeedsBuild();
    }();
    m.allowed = m.hash = now.hash;   // the player asked for it
    SaveChoices();
    m.changed = !same;
    if (!same) return m.Error("Its hooks, patches or options changed: start the game again");
    m.want = true;
    m.reload = true;
}

void Options(Mod& m) {
    bool save = false;
    ImGui::Indent();
    for (auto& o : m.options) {
        ImGui::PushID(o->key.c_str());
        double v = o->value;
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
        if (o->kind == Option::Kind::Switch) {
            bool b = v != 0;
            if (ImGui::Checkbox(o->label.c_str(), &b)) o->value = b ? 1 : 0, save = true;
        } else if (o->kind == Option::Kind::Choice) {
            int i = int(v) - 1;
            if (ImGui::BeginCombo(o->label.c_str(), i >= 0 && i < int(o->choices.size()) ? o->choices[size_t(i)].c_str() : "")) {
                for (int k = 0; k < int(o->choices.size()); k++)
                    if (ImGui::Selectable((o->choices[size_t(k)] + "##" + std::to_string(k)).c_str(), k == i)) o->value = k + 1, save = true;
                ImGui::EndCombo();
            }
        } else if (o->kind == Option::Kind::Whole) {
            int i = int(std::llround(v));
            if (ImGui::SliderInt(o->label.c_str(), &i, int(o->min), int(o->max), "%d", ImGuiSliderFlags_AlwaysClamp)) o->value = i;
            save |= ImGui::IsItemDeactivatedAfterEdit();
        } else {
            float f = float(v);
            if (ImGui::SliderFloat(o->label.c_str(), &f, float(o->min), float(o->max), "%.2f", ImGuiSliderFlags_AlwaysClamp)) o->value = f;
            save |= ImGui::IsItemDeactivatedAfterEdit();
        }
        if (!o->tip.empty() && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", o->tip.c_str());
        if (o->value != o->standard) {
            ImGui::SameLine();
            if (ImGui::SmallButton("Default")) o->value = o->standard, save = true;
        }
        ImGui::PopID();
    }
    ImGui::Unindent();
    if (save) SaveChoices();
}

void TurnOn(Mod& m) {
    m.on = true;
    m.Error("");
    SaveChoices();
    if (g_image_ready && (m.built || !m.NeedsBuild())) m.want = true;
}

// it is on, but only the next start can put it into the game's code
bool Waits(Mod& m) {
    if (!m.on || !m.refused.empty() || (m.requires_xl && !XlInstalled())) return false;
    return m.changed || (!m.built && m.NeedsBuild() && m.Error().empty());
}

std::string g_restart_error;

void Restart() {
    int waiting = 0;
    for (auto& m : g_mods) waiting += Waits(*m);
    if (waiting) {
        ImGui::Spacing();
        ImGui::Text(waiting == 1 ? "%d code mod waits for a restart." : "%d code mods wait for a restart.", waiting);
        ImGui::SameLine();
        if (ImGui::Button("Restart now")) {
            g_restart_error.clear();
            ImGui::OpenPopup("Restart the game?");
        }
    }
    ImVec2 middle(ImGui::GetIO().DisplaySize.x * 0.5f, ImGui::GetIO().DisplaySize.y * 0.5f);
    ImGui::SetNextWindowPos(middle, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal("Restart the game?", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) return;
    ImGui::TextUnformatted("The game closes and starts again. Anything not saved in the game is lost.\n\n"
                           "It prepares itself for the code mods first, which can take a minute.");
    if (!g_restart_error.empty()) ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "%s", g_restart_error.c_str());
    ImGui::Separator();
    if (ImGui::Button("Restart") && RestartGame(g_restart_error)) {
        // closed on purpose: the next start doesn't ask whether the code mods stopped this one
        std::error_code ec;
        fs::remove(MarkerFile(), ec);
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void Ask() {
    ImVec2 middle(ImGui::GetIO().DisplaySize.x * 0.5f, ImGui::GetIO().DisplaySize.y * 0.5f);
    ImGui::SetNextWindowPos(middle, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal("Turn on this code mod?", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) return;
    if (!g_asking) {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }
    Mod& m = *g_asking;
    ImGui::Text("%s, by %s", m.name.c_str(), m.author.c_str());
    if (!m.allowed.empty()) ImGui::TextUnformatted("It changed since you turned it on.");
    ImGui::Separator();
    ImGui::TextUnformatted("A code mod changes how the game runs. It can make the game crash, or leave wrong\n"
                           "things in your save that stay after you turn it off. Only use mods from people you trust.\n\n"
                           "Your save is copied to the save_backup folder first.");
    if (!m.patches.empty())
        ImGui::TextUnformatted("\nIt changes the game's program itself. A mistake in it can freeze the game.");
    if (!m.built && m.NeedsBuild())
        ImGui::TextUnformatted("\nIt starts after a restart: turn it on, then press Restart now.");
    if (!g_ask_error.empty()) ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "%s", g_ask_error.c_str());
    ImGui::Separator();
    if (ImGui::Button("Turn it on")) {
        g_ask_error.clear();
        if (SaveBackup(g_ask_error)) {
            m.allowed = m.hash;
            TurnOn(m);
            g_asking = nullptr;
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) {
        g_asking = nullptr;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

}  // namespace

void CodeModsTab() {
    if (!ImGui::BeginTabItem("Code mods")) return;
    bool ask = false;
    if (!g_notice.empty()) ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "%s", g_notice.c_str());
    for (auto& p : g_mods) {
        Mod& m = *p;
        ImGui::PushID(m.folder.c_str());
        std::string error = m.Error();
        bool no_xl = m.requires_xl && !XlInstalled(), usable = m.refused.empty() && !no_xl;
        std::string label = m.name + (m.version.empty() ? "" : " " + m.version) + " (by " + m.author + ")";
        bool on = m.on;
        if (!usable) ImGui::BeginDisabled();
        if (ImGui::Checkbox(label.c_str(), &on)) {
            if (!on) {
                m.on = false;
                m.want = false;
                SaveChoices();
            } else if (m.Allowed()) {
                TurnOn(m);
            } else {
                g_asking = &m;
                g_ask_error.clear();
                ask = true;
            }
        }
        if (!usable) ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            std::string tip = (m.description.empty() ? std::string("(no description)") : m.description) + "\n\nFolder: mods\\" + m.folder;
            if (m.requires_xl) tip += "\nNeeds Xtreme Legends installed.";
            uint32_t calls = 0;
            for (auto& h : m.hooks) calls += h->count;
            if (m.running && !m.hooks.empty()) tip += "\nHooks run so far: " + std::to_string(calls);
            calls = 0;
            for (auto& p : m.patches) calls += p->count;
            if (m.running && !m.patches.empty()) tip += "\nPatches run so far: " + std::to_string(calls);
            ImGui::SetTooltip("%s", tip.c_str());
        }
        if (m.on && m.running) {
            ImGui::SameLine();
            if (ImGui::SmallButton("Reload")) ReadAgain(m);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("For making mods: reads the mod's files again and starts it from the beginning.");
        } else if (m.on && !m.built && m.NeedsBuild() && error.empty()) {
            ImGui::SameLine();
            ImGui::TextDisabled("(on at the next start)");
        } else if (m.on && !error.empty()) {
            ImGui::SameLine();
            if (ImGui::SmallButton("Try again")) ReadAgain(m);
        }
        const std::string& why = !m.refused.empty() ? m.refused : error;
        if (no_xl) ImGui::TextDisabled("    Needs Xtreme Legends installed.");
        if (!why.empty()) {
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetFontSize() * 44);
            ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "    %s", why.c_str());
            ImGui::PopTextWrapPos();
        }
        if (m.on && !m.options.empty()) Options(m);
        ImGui::PopID();
    }
    if (g_mods.empty()) ImGui::TextDisabled("No code mods installed.");
    if (ask) ImGui::OpenPopup("Turn on this code mod?");
    Ask();
    Restart();
    ImGui::Separator();
    ImGui::TextDisabled("Scripts and code changes by other players: a folder each in mods\\ beside the exe (CODE_MODS.md).");
    ImGui::TextDisabled("They are not made or checked by the PC port. Turning one off works at once.");
    ImGui::EndTabItem();
}

}  // namespace dw3

// [[host_call]] in config/game.toml: the calls the start-up build puts at the mods' addresses, arg = the hook's number
void Dw3ModHook(X86Context& ctx, uint8_t* base, uint32_t number) {
    (void)base;
    dw3::RunHook(ctx, number);
}

// ... a hook with "to": true jumps there
bool Dw3ModSkip(X86Context& ctx, uint8_t* base, uint32_t number) {
    (void)base;
    return dw3::RunHook(ctx, number);
}
