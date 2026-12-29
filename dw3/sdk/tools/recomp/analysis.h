#pragma once
#include <Zydis/Zydis.h>

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "xbe/xbe.h"

struct Hook {
    struct Exit {
        bool set = false, ret = false;
        uint32_t to = 0;
    };
    uint32_t at = 0;
    std::string call;
    bool after = false;
    Exit on_true, on_false;
    bool has_arg = false;  // call takes arg after ctx and base
    uint32_t arg = 0;
    uint32_t size = 0;      // the bytes the code at on_true stands in for (whole instructions), 0: a plain hook
    bool in_place = false;  // that code is size bytes written for at: its branches count from there
    bool Returns() const { return on_true.set || on_false.set; }
};

// how a host function is called: returning bool, taking a number after ctx and base
struct HostCall {
    bool returns = false, has_arg = false;
    bool operator==(const HostCall&) const = default;
};

struct Config {
    std::string xbe_path;
    uint32_t title = 0, entry = 0;  // the image xbe_symbols wrote the config for, 0 = unchecked
    std::set<uint32_t> trace;       // functions whose calls and results are logged
    std::string out_dir;
    std::string library;  // the game code DLL, named in the generated exports.def
    std::vector<std::string> code_sections;
    std::vector<std::string> code_prefixes;
    uint32_t partitions = 128;
    std::map<uint32_t, std::string> functions;  // extra entry points
    // names the host binds to: functions it replaces and data it reads; 0 = not in this image
    std::map<std::string, uint32_t> symbols, data;
    std::map<std::string, uint32_t> layout;     // XDK data layout, emitted as XDK_<name>
    std::map<std::string, std::vector<std::string>> abi;  // where a symbol takes each argument, emitted as IMAGE_ABI
    std::set<uint32_t> no_gap_fill;             // section starts to skip in gap fill
    std::vector<std::pair<uint32_t, uint32_t>> data_ranges;  // data inside code sections
    bool gap_fill = true;
    bool pointer_seeds = true;
    std::multimap<uint32_t, Hook> hooks;
    uint32_t mod_at = 0;             // [mod_code]: code of the player's mods, outside the image, reached by hooks
    std::vector<uint8_t> mod_bytes;
    std::map<std::string, HostCall> host_calls;          // declared and exported though no hook here calls them
    std::map<uint32_t, uint32_t> function_ends;          // declared entries, exclusive decode limit or 0
    std::map<uint32_t, std::vector<uint32_t>> switches;  // indirect jmp to its targets
};

enum class Flow : uint8_t { Normal, Jcc, Jmp, JmpIndirect, Call, CallIndirect, Ret, Stop, Invalid };

struct Insn {
    uint8_t len = 0;
    Flow flow = Flow::Invalid;
    uint32_t target = 0;  // direct branch or call target
};

struct JumpTable {
    uint32_t insn = 0;   // the jmp
    uint32_t table = 0;  // dword table
    std::vector<uint32_t> targets;
    std::vector<uint32_t> slots;  // where each target was read
};

class Analysis {
public:
    Analysis(const xbe::Image& img, const Config& cfg);
    void Run();
    // the code at cfg.mod_at (in img by then), followed from the hooks that jump there; false after saying what is wrong.
    // After Run, so the image's own code is analysed as without it
    bool AddModCode();
    bool InMod(uint32_t va) const { return va >= cfg.mod_at && va - cfg.mod_at < cfg.mod_bytes.size(); }
    // where a branch at va goes, by its displacement; in place code (Hook::in_place) counts from its original address
    uint32_t BranchTarget(uint32_t va, uint32_t next, int64_t displacement) const;
    std::map<uint32_t, const Hook*> mod_owner;  // a decoded instruction of the mods' code, the hook it belongs to

    bool IsCode(uint32_t va) const { return va >= lo_ && va < hi_ && code_[va - lo_]; }
    // past a section's file data, in the zeros the loader adds up to its virtual size
    bool InTail(uint32_t va) const {
        const xbe::Section* s = img.SectionAt(va);
        return s && va >= s->va + s->rsize;
    }
    bool Decode(uint32_t va, ZydisDecodedInstruction& insn, ZydisDecodedOperand* ops) const;
    const Insn* InsnAt(uint32_t va) const {
        auto it = insns_.find(va);
        return it == insns_.end() ? nullptr : &it->second;
    }

    const xbe::Image& img;
    const Config& cfg;
    uint32_t lo_ = 0, hi_ = 0;
    std::set<uint32_t> functions;
    std::unordered_map<uint32_t, JumpTable> jump_tables;  // keyed by jmp address
    std::unordered_map<uint32_t, Insn> insns_;
    std::set<uint32_t> continuations;  // where C++ catch blocks resume, reached by the CRT's jmp eax

    // body of a function: instruction addresses reachable without entering other entries
    std::vector<uint32_t> Body(uint32_t entry) const;

    // "push imm32; ret" is a jump to imm32 (patches use it to jump anywhere): the target for a ret at va, else 0
    uint32_t PushRetTarget(uint32_t va) const;

private:
    bool DecodeFlow(uint32_t va, Insn& out, JumpTable* jt);
    bool Walk(uint32_t entry, bool trusted, std::vector<uint32_t>* calls);
    void SeedPointers(bool late = false);
    bool PlausibleEntry(uint32_t va) const;
    void Adopt(const std::vector<uint32_t>& calls, bool trusted);
    void GapFill();
    void EhContinuations();
    void MakeFunction(uint32_t va);
    bool ReadTable(uint32_t jmp_va, const ZydisDecodedOperand& mem, JumpTable& jt);
    bool SledTable(uint32_t jmp_va, const uint32_t* ring, int nring, JumpTable& jt);

    ZydisDecoder dec_;
    std::vector<uint8_t> code_;   // 1 = byte belongs to a code section
    std::vector<uint8_t> cover_;  // 0 unknown, 1 insn start, 2 insn body, 3 data
    const uint8_t* Bytes(uint32_t va, uint32_t& avail) const;
};
