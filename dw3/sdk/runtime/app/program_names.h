// The names a Windows program and its import library go by, read from the files: whether a <exe>.dll built earlier fits
// this executable is known before Windows loads it (app/game_code.cpp)
#pragma once
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace app {

using Names = std::set<std::string>;

inline std::vector<uint8_t> FileBytes(const std::filesystem::path& path) {
    std::ifstream f(path, std::ios::binary);
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}

// a 64-bit program's tables; every read past the file's end is a 0 or an empty name
class ProgramFile {
public:
    explicit ProgramFile(std::vector<uint8_t> bytes) : bytes_(std::move(bytes)) {
        header_ = At<uint32_t>(0x3C);
        ok_ = At<uint16_t>(0) == 0x5A4D && At<uint32_t>(header_) == 0x4550 && At<uint16_t>(header_ + 24) == 0x20B;
    }
    bool Ok() const { return ok_; }

    // the names it offers other modules
    Names Exports() const {
        Names names;
        uint32_t table = Directory(0);
        if (!table) return names;
        uint32_t count = Rva<uint32_t>(table + 24), list = Rva<uint32_t>(table + 32);
        for (uint32_t i = 0; i < count && i < kMost; i++) names.insert(Name(Rva<uint32_t>(list + i * 4)));
        return names;
    }

    // the names it needs of one module, which Windows looks up as it loads
    Names Imports(std::string_view module) const {
        Names names;
        uint32_t table = Directory(1);
        for (uint32_t m = 0; table && m < kMost; m++, table += 20) {
            uint32_t name = Rva<uint32_t>(table + 12);
            if (!name) break;
            if (_stricmp(Name(name).c_str(), std::string(module).c_str())) continue;
            uint32_t list = Rva<uint32_t>(table);
            if (!list) list = Rva<uint32_t>(table + 16);
            for (uint32_t i = 0; i < kMost; i++) {
                uint64_t entry = Rva<uint64_t>(list + i * 8);
                if (!entry) break;
                if (!(entry >> 63)) names.insert(Name(uint32_t(entry) + 2));
            }
        }
        return names;
    }

private:
    static constexpr uint32_t kMost = 1 << 20;

    template <class T>
    T At(size_t at) const {
        T value{};
        if (at < bytes_.size() && sizeof(T) <= bytes_.size() - at) std::memcpy(&value, bytes_.data() + at, sizeof(T));
        return value;
    }
    uint32_t Directory(uint32_t index) const { return ok_ ? At<uint32_t>(header_ + 24 + 112 + index * 8) : 0; }
    size_t Offset(uint32_t rva) const {
        size_t section = size_t(header_) + 24 + At<uint16_t>(header_ + 20);
        for (uint32_t i = 0; i < At<uint16_t>(header_ + 6); i++, section += 40) {
            uint32_t start = At<uint32_t>(section + 12), size = At<uint32_t>(section + 16);
            if (rva >= start && rva - start < size) return size_t(At<uint32_t>(section + 20)) + (rva - start);
        }
        return SIZE_MAX;
    }
    template <class T>
    T Rva(uint32_t rva) const {
        return At<T>(Offset(rva));
    }
    std::string Name(uint32_t rva) const {
        size_t at = Offset(rva), end = at;
        while (end < bytes_.size() && bytes_[end]) end++;
        return end < bytes_.size() ? std::string(bytes_.begin() + at, bytes_.begin() + end) : std::string();
    }

    std::vector<uint8_t> bytes_;
    uint32_t header_ = 0;
    bool ok_ = false;
};

// the names an import library gives, from the symbol list its first member is; none when it cannot be read
inline std::optional<Names> LibraryNames(const std::filesystem::path& path) {
    std::vector<uint8_t> b = FileBytes(path);
    constexpr size_t kList = 8 + 60;  // the archive's mark and the member's header
    if (b.size() < kList + 4 || std::memcmp(b.data(), "!<arch>\n/ ", 10)) return {};
    size_t end = kList + std::strtoull(std::string(b.begin() + 56, b.begin() + 66).c_str(), nullptr, 10);
    if (end > b.size()) return {};
    size_t count = size_t(b[kList]) << 24 | size_t(b[kList + 1]) << 16 | size_t(b[kList + 2]) << 8 | b[kList + 3];
    Names names;
    constexpr std::string_view kImport = "__imp_";
    size_t at = kList + 4 + count * 4;
    for (size_t i = 0; i < count && at < end; i++) {
        size_t stop = at;
        while (stop < end && b[stop]) stop++;
        std::string name(b.begin() + at, b.begin() + stop);
        if (name.starts_with(kImport)) names.insert(name.substr(kImport.size()));
        at = stop + 1;
    }
    return names;
}

}  // namespace app
