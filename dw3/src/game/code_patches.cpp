// Opcode changes of the players' code mods (CODE_MODS.md): the machine code for their [[patch]]es.
//
// The game's program is compiled, so new opcodes can't be written over the old ones. A patch's new code gets a place of
// its own instead (code_mods.cpp puts it in the game's memory and in the start-up build's config), and a hook at the
// patched address jumps there while the mod is on. So a patch is switched on and off as a script's hook is.
//
// Assembly is a stranger's text for a compiler on the player's PC: only instructions, labels, constants and plain data
// get through (no .incbin, .include, macros), the assembler's object is read here, and nothing of it is ever run as a
// program: the start-up build translates it like the game's own code.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <set>
#include <sstream>

#include "app/app.h"
#include "core/log.h"
#include "game/code_patches.h"

namespace dw3 {

namespace {

namespace fs = std::filesystem;

constexpr size_t kMaxText = 256u << 10, kMaxBlock = 64u << 10;   // a mod
constexpr DWORD kAssembleMs = 20000;

bool Letter(char c) { return std::isalpha(uint8_t(c)) || c == '_'; }
bool Word(char c) { return std::isalnum(uint8_t(c)) || c == '_'; }

std::string Trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

std::string Lower(std::string s) {
    for (char& c : s) c = char(std::tolower(uint8_t(c)));
    return s;
}

std::string GameName(uint32_t va) {
    char s[24];
    std::snprintf(s, sizeof(s), "game_%08X", va);
    return s;
}

// 0x1234, 1234h or 1234
bool Number(const std::string& s, uint32_t& out) {
    std::string t = Lower(s);
    int base = 10;
    if (t.rfind("0x", 0) == 0) base = 16, t = t.substr(2);
    else if (!t.empty() && t.back() == 'h') base = 16, t.pop_back();
    if (t.empty() || t.size() > 10) return false;
    for (char c : t)
        if (base == 16 ? !std::isxdigit(uint8_t(c)) : !std::isdigit(uint8_t(c))) return false;
    unsigned long long v = std::strtoull(t.c_str(), nullptr, base);
    if (v > 0xFFFFFFFFull) return false;
    out = uint32_t(v);
    return true;
}

bool Jump(const std::string& m) { return m == "call" || m == "jmp" || m.rfind("loop", 0) == 0 || (m.size() > 1 && m[0] == 'j'); }

// one line: comments off, checked, addresses of the game as names; an empty error is a good one
std::string Line(const std::string& raw, uint32_t back, std::string& error) {
    std::string s;
    bool quoted = false;
    for (size_t i = 0; i < raw.size(); i++) {
        char c = raw[i];
        if (quoted && c == '\\' && i + 1 < raw.size()) {
            s += c;
            s += raw[++i];
            continue;
        }
        if (c == '"') quoted = !quoted;
        if (!quoted && (c == ';' || c == '#' || (c == '/' && i + 1 < raw.size() && raw[i + 1] == '/'))) break;
        s += c;
    }
    for (char c : s)
        if ((uint8_t(c) < 0x20 && c != '\t') || uint8_t(c) > 0x7E) {
            error = "a letter that doesn't belong in assembly";
            return {};
        }
    if (quoted) error = "a \" without its other one";
    s = Trim(s);
    std::string labels;
    for (;;) {   // name:
        size_t n = 0;
        while (n < s.size() && (Word(s[n]) || s[n] == '.')) n++;
        if (!n || n >= s.size() || s[n] != ':') break;
        std::string name = s.substr(0, n);
        std::string low = Lower(name);
        if (!Letter(name[0]) || low == "back" || low.rfind("game_", 0) == 0 || low.rfind("opt_", 0) == 0 || low.rfind("__", 0) == 0) {
            error = "\"" + name + "\" can't be a label's name";
            return {};
        }
        labels += name + ": ";
        s = Trim(s.substr(n + 1));
    }
    if (s.empty()) return labels;
    size_t n = s[0] == '.' ? 1 : 0;
    while (n < s.size() && Word(s[n])) n++;
    std::string first = Lower(s.substr(0, n)), rest = Trim(s.substr(n));
    static const std::map<std::string, std::string> data{{"db", ".byte"}, {"dw", ".short"}, {"dd", ".long"}, {"dq", ".quad"}};
    if (auto d = data.find(first); d != data.end()) first = d->second, s = first + " " + rest;
    if (first.empty() || (first[0] != '.' && !Letter(first[0]))) {
        error = "\"" + s.substr(0, 40) + "\" is no instruction";
        return {};
    }
    if (first[0] == '.') {
        static const std::set<std::string> plain{".byte", ".short", ".word", ".long", ".quad", ".float", ".double", ".ascii", ".asciz"};
        static const std::map<std::string, uint32_t> sized{{".space", 0x4000}, {".zero", 0x4000}, {".balign", 0x100}};
        uint32_t v = 0;
        auto z = sized.find(first);
        if (z != sized.end() ? !Number(rest, v) || !v || v > z->second : !plain.count(first)) {
            error = "\"" + s.substr(0, 40) + "\" can't be used in a mod";
            return {};
        }
    }
    // the words outside quotes; brackets are counted here, clang takes "[ebx" for address 0 without a word
    std::string out;
    quoted = false;
    int square = 0, round = 0;
    for (size_t i = 0; i < s.size();) {
        char c = s[i];
        if (quoted && c == '\\') {
            out += s.substr(i, 2);
            i += 2;
            continue;
        }
        if (c == '"') quoted = !quoted;
        if (quoted || !(Word(c) || c == '.')) {
            if (!quoted) square += c == '[' ? 1 : c == ']' ? -1 : 0, round += c == '(' ? 1 : c == ')' ? -1 : 0;
            if (square < 0 || square > 1 || round < 0) break;
            out += c;
            i++;
            continue;
        }
        size_t e = i;
        while (e < s.size() && (Word(s[e]) || s[e] == '.')) e++;
        std::string w = s.substr(i, e - i), low = Lower(w);
        i = e;
        if (std::isdigit(uint8_t(w[0])) && low.rfind("0x", 0) != 0 && low.back() != 'h' && low.find('.') == std::string::npos) {
            size_t digits = 0;
            while (digits < low.size() && std::isdigit(uint8_t(low[digits]))) digits++;
            bool label = digits + 1 == low.size() && (low.back() == 'b' || low.back() == 'f');   // 1b, 1f
            bool real = digits < low.size() && low[digits] == 'e' && first[0] == '.';
            if (digits < low.size() && !label && !real) {
                error = w + ": hexadecimal numbers are written 0x" + w;
                return {};
            }
        }
        if (low == "back") w = GameName(back);
        out += w;
    }
    if (square || round) {
        error = "a bracket without its other one";
        return {};
    }
    if (uint32_t va = 0; Jump(first) && Number(rest, va)) out = first + " " + GameName(va);
    return labels + out;
}

template <typename T>
bool At(const std::vector<uint8_t>& f, size_t o, T& out) {
    if (o + sizeof(T) > f.size()) return false;
    std::memcpy(&out, f.data() + o, sizeof(T));
    return true;
}

// the assembler's object (COFF, 32 bit x86): its .text and what has to be filled in there
bool ReadObject(const std::vector<uint8_t>& f, CodeBlock& out, std::string& error) {
    error = "the assembler's file can't be read";
    uint16_t machine = 0, sections = 0, optional = 0;
    uint32_t symbols = 0, count = 0;
    if (!At(f, 0, machine) || !At(f, 2, sections) || !At(f, 8, symbols) || !At(f, 12, count) || !At(f, 16, optional) || machine != 0x14C) return false;
    int text = 0;
    uint32_t size = 0, raw = 0, relocations = 0;
    uint16_t fixes = 0;
    for (int i = 0; i < sections; i++) {
        size_t h = 20 + optional + size_t(i) * 40;
        if (h + 40 > f.size()) return false;
        if (std::memcmp(f.data() + h, ".text\0\0", 8)) continue;
        text = i + 1;
        At(f, h + 16, size), At(f, h + 20, raw), At(f, h + 24, relocations), At(f, h + 32, fixes);
    }
    if (!text || !size || size_t(raw) + size > f.size() || fixes == 0xFFFF) return false;
    if (size > kMaxBlock) {
        error = "more than 64 KB of code";
        return false;
    }
    out.bytes.assign(f.begin() + raw, f.begin() + raw + size);
    struct Symbol {
        std::string name;
        uint32_t value = 0;
        int16_t section = 0;
    };
    auto symbol = [&](uint32_t i, Symbol& s, uint8_t& extra) {
        size_t o = size_t(symbols) + size_t(i) * 18;
        uint32_t zero = 0, at = 0;
        if (i >= count || !At(f, o, zero) || !At(f, o + 4, at) || !At(f, o + 8, s.value) || !At(f, o + 12, s.section) || !At(f, o + 17, extra)) return false;
        size_t from = zero ? o : size_t(symbols) + size_t(count) * 18 + at, most = zero ? 8 : 256;
        s.name.clear();
        for (size_t k = from; k < f.size() && k < from + most && f[k]; k++) s.name += char(f[k]);
        return true;
    };
    for (uint32_t i = 0; i < count;) {
        Symbol s;
        uint8_t extra = 0;
        if (!symbol(i, s, extra)) return false;
        if (s.section == text && s.name != ".text" && s.value <= size) out.labels[s.name] = s.value;
        i += 1u + extra;
    }
    for (uint32_t i = 0; i < fixes; i++) {
        size_t o = size_t(relocations) + size_t(i) * 10;
        uint32_t index = 0;
        uint16_t type = 0;
        CodeBlock::Fix x;
        Symbol s;
        uint8_t extra = 0;
        if (!At(f, o, x.offset) || !At(f, o + 4, index) || !At(f, o + 8, type) || !symbol(index, s, extra) || size_t(x.offset) + 4 > size) return false;
        x.relative = type == 0x14;   // IMAGE_REL_I386_REL32, else DIR32
        if (!x.relative && type != 6) {
            error = "\"" + s.name + "\" is used in a way that doesn't work here";
            return false;
        }
        if (s.section == text) {
            x.to = s.value;
        } else if (s.section == -1) {
            x.to = s.value;
            x.game = true;
        } else if (s.name.rfind("game_", 0) == 0) {
            x.to = uint32_t(std::strtoul(s.name.c_str() + 5, nullptr, 16));
            x.game = true;
        } else {
            error = "\"" + s.name + "\" is neither a label nor an option";
            return false;
        }
        out.fixes.push_back(x);
    }
    error.clear();
    return true;
}

std::vector<uint8_t> ReadFile(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}

// "guard.asm:9:2: error: unknown token" -> "guard.asm, line 9: unknown token"
std::string FirstError(const std::vector<uint8_t>& log) {
    std::istringstream lines(std::string(log.begin(), log.end()));
    for (std::string line; std::getline(lines, line);) {
        size_t e = line.find(": error: ");
        if (e == std::string::npos) continue;
        std::string what = line.substr(e + 9), where = line.substr(0, e);
        while (!what.empty() && what.back() == '\r') what.pop_back();
        size_t column = where.rfind(':'), row = column == std::string::npos ? column : where.rfind(':', column - 1);
        if (row == std::string::npos || (row > 2 && where.compare(row - 2, 2, ".s") == 0)) return what;   // (.s: our own file, no line of the mod's)
        return where.substr(0, row) + ", line " + where.substr(row + 1, column - row - 1) + ": " + what;
    }
    return "the assembler failed";
}

bool RunAssembler(const fs::path& clang, const fs::path& dir, const std::string& name, std::string& error) {
    SECURITY_ATTRIBUTES inherit{sizeof(inherit), nullptr, TRUE};
    fs::path log = dir / (name + ".txt");
    HANDLE out = CreateFileW(log.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &inherit, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    STARTUPINFOW si{sizeof(si)};
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = si.hStdError = out;
    PROCESS_INFORMATION pi{};
    std::wstring n(name.begin(), name.end());   // (a hash)
    std::wstring command = L"\"" + clang.wstring() + L"\" -target i386-pc-windows-msvc -x assembler -c " + n + L".s -o " + n + L".tmp";
    bool started = CreateProcessW(clang.c_str(), command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, dir.c_str(), &si, &pi);
    DWORD code = 1;
    if (started) {
        if (WaitForSingleObject(pi.hProcess, kAssembleMs) == WAIT_TIMEOUT) {
            TerminateProcess(pi.hProcess, 1);
            WaitForSingleObject(pi.hProcess, 1000);
        }
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
    error = !started ? "compiler\\clang.exe could not be started" : code ? FirstError(ReadFile(log)) : std::string();
    std::error_code ec;
    fs::remove(log, ec);
    fs::remove(dir / (name + ".s"), ec);
    fs::path object = dir / (name + ".tmp");
    if (code) fs::remove(object, ec);
    else fs::rename(object, dir / (name + ".obj"), ec);
    if (!code && ec) error = "the assembled code can't be saved in mods\\.code_mods";
    return error.empty();
}

}  // namespace

std::vector<uint8_t> CodeBlock::At(uint32_t base) const {
    std::vector<uint8_t> out = bytes;
    for (const Fix& f : fixes) {
        uint32_t v = 0;
        std::memcpy(&v, out.data() + f.offset, 4);
        v += f.game ? f.to : base + f.to;
        if (f.relative) v -= base + f.offset + 4;
        std::memcpy(out.data() + f.offset, &v, 4);
    }
    return out;
}

bool ReadHexBytes(const std::string& text, std::vector<uint8_t>& out) {
    out.clear();
    std::istringstream words(text);
    for (std::string w; words >> w;) {
        if (w.size() % 2) return false;
        for (size_t i = 0; i < w.size(); i += 2) {
            if (!std::isxdigit(uint8_t(w[i])) || !std::isxdigit(uint8_t(w[i + 1]))) return false;
            out.push_back(uint8_t(std::strtoul(w.substr(i, 2).c_str(), nullptr, 16)));
        }
    }
    return !out.empty() && out.size() <= 256;
}

std::string HexBytes(const uint8_t* p, size_t n) {
    std::string s;
    for (size_t i = 0; i < n; i++) {
        char b[4];
        std::snprintf(b, sizeof(b), i ? " %02X" : "%02X", p[i]);
        s += b;
    }
    return s;
}

bool PatchSource(const std::vector<std::unique_ptr<CodePatch>>& patches, const std::vector<CodeOption>& options, std::string& source, std::string& error) {
    source = ".intel_syntax noprefix\n.text\n";
    for (const CodeOption& o : options) source += "opt_" + o.key + ": .long 0\n";   // code_mods.cpp keeps them up to date
    size_t total = 0;
    for (size_t i = 0; i < patches.size(); i++) {
        const CodePatch& p = *patches[i];
        source += ".balign 16\n__patch_" + std::to_string(i) + ":\n";
        if (!p.bytes.empty()) {
            source += ".byte ";
            for (size_t k = 0; k < p.bytes.size(); k++) source += (k ? "," : "") + std::to_string(p.bytes[k]);
            source += "\n";
        } else {
            total += p.text.size();
            if (total > kMaxText) {
                error = "more than 256 KB of assembly";
                return false;
            }
            source += "# 1 \"" + p.file + "\"\n";
            std::istringstream lines(p.text);
            int number = 0;
            for (std::string line; std::getline(lines, line);) {
                number++;
                if (!line.empty() && line.back() == '\r') line.pop_back();
                std::string why, good = Line(line, p.End(), why);
                if (!why.empty()) {
                    error = p.file + ", line " + std::to_string(number) + ": " + why;
                    return false;
                }
                source += good + "\n";
            }
        }
        source += "jmp " + GameName(p.End()) + "\n";
    }
    return true;
}

bool AssemblePatches(const std::string& source, const fs::path& cache, const fs::path& clang, std::vector<std::unique_ptr<CodePatch>>& patches, CodeBlock& out,
                     bool& no_compiler, std::string& error) {
    out = CodeBlock();
    no_compiler = false;
    std::string name = app::Sha1(std::vector<uint8_t>(source.begin(), source.end()));
    fs::path object = cache / (name + ".obj");
    std::error_code ec;
    if (!fs::exists(object, ec)) {
        if (!fs::exists(clang, ec)) {
            no_compiler = true;
            return false;
        }
        fs::create_directories(cache, ec);
        std::ofstream(cache / (name + ".s"), std::ios::binary) << source;
        if (!RunAssembler(clang, cache, name, error)) return false;
    }
    if (!ReadObject(ReadFile(object), out, error)) {
        fs::remove(object, ec);
        return false;
    }
    for (size_t i = 0; i < patches.size(); i++) {
        auto at = out.labels.find("__patch_" + std::to_string(i));
        if (at == out.labels.end()) {
            error = "the assembler's file can't be read";
            return false;
        }
        patches[i]->code = at->second;
        out.labels.erase(at);
    }
    return true;
}

}  // namespace dw3
