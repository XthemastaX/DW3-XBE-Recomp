#pragma once
// Opcode changes of the players' code mods (src/game/code_patches.cpp, CODE_MODS.md): [[patch]] in mod.toml
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace dw3 {

struct CodePatch {
    uint32_t at = 0;
    std::vector<uint8_t> expect;   // the game's instructions there, replaced
    std::vector<uint8_t> bytes;    // as many new ones, or
    std::string text, file;        // assembly and the file it is from, for messages
    uint32_t code = 0;             // where the new code is in the mod's block
    std::atomic<uint32_t> count{0};
    uint32_t End() const { return at + uint32_t(expect.size()); }
};

struct CodeOption {
    std::string key;
    bool real = false;   // a 32 bit float, else a whole number
};

// a mod's patches as machine code, to be put anywhere
struct CodeBlock {
    struct Fix {
        uint32_t offset = 0, to = 0;       // to: in the block, or an address of the game
        bool relative = false, game = false;
    };
    std::vector<uint8_t> bytes;
    std::vector<Fix> fixes;
    std::map<std::string, uint32_t> labels;   // offsets
    std::vector<uint8_t> At(uint32_t base) const;
};

bool ReadHexBytes(const std::string& text, std::vector<uint8_t>& out);
std::string HexBytes(const uint8_t* p, size_t n);
// the assembler text of a whole mod, checked: instructions, labels and data only. False: error says what is wrong
bool PatchSource(const std::vector<std::unique_ptr<CodePatch>>& patches, const std::vector<CodeOption>& options, std::string& source, std::string& error);
// through the compiler folder's clang.exe, or as kept in cache from an earlier start; no_compiler: there is neither
bool AssemblePatches(const std::string& source, const std::filesystem::path& cache, const std::filesystem::path& clang, std::vector<std::unique_ptr<CodePatch>>& patches,
                     CodeBlock& out, bool& no_compiler, std::string& error);

}  // namespace dw3
