// Movie audio patches: a language pack's sound for a movie without a second copy of it (tools/xmv/audio_patch.py).
// The patch (.xap) holds the other language's audio for the English movie (<name>U.XMV), packet by packet, at the same
// rate and channels, so it fits that movie's audio slots and the file keeps its size and layout. When the game opens
// a movie the pack has a patch for, it opens the English file instead (src/game/xl_mode.cpp's open filter) and the
// patch's bytes are laid over it as it is read (the read filter).
//
// .xap v2: "XAPT", u32 2, u32 audio tracks, u32 packets, u32 n, then per patched track: u32 track, u32 length in each
// packet, its audio bytes. It fits any encode of the English movie with the same audio layout (a player's own
// conversion included, whatever its video bytes); a movie whose packets carry other amounts is not patched.
// .xap v1 (older): "XAPT", u32 1, u64 source size, u32 source CRC-32, u32 0, u32 tracks, u32 n, {u64 offset, u32
// length} * n, the runs' bytes: only for the one file it was made from.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "core/log.h"

namespace dw3 {

namespace {

struct Run {
    uint64_t off;
    uint32_t len;
    size_t at;   // in data
};

struct Patch {
    std::vector<Run> runs;   // sorted by offset, not overlapping
    std::vector<uint8_t> data;
};

std::mutex g_lock;
std::map<std::string, Patch> g_open;                 // Xbox path (as opened) -> its patch
std::map<std::string, uint32_t> g_crc;               // English file (path | size | time) -> CRC-32

uint32_t Crc32(const std::filesystem::path& p) {
    static const std::array<uint32_t, 256> table = [] {
        std::array<uint32_t, 256> t{};
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    std::ifstream f(p, std::ios::binary);
    std::vector<char> buf(1 << 20);
    uint32_t c = 0xFFFFFFFFu;
    while (f) {
        f.read(buf.data(), std::streamsize(buf.size()));
        std::streamsize n = f.gcount();
        for (std::streamsize i = 0; i < n; i++) c = table[(c ^ uint8_t(buf[size_t(i)])) & 0xFF] ^ (c >> 8);
    }
    return c ^ 0xFFFFFFFFu;
}

// an XMV's audio slots, from its packet headers: [packet][track] = {file offset, length}; false if unreadable
bool Layout(const std::filesystem::path& p, uint64_t size, uint32_t& tracks,
            std::vector<std::vector<std::pair<uint64_t, uint32_t>>>& rows) {
    std::ifstream f(p, std::ios::binary);
    uint8_t h[36];
    if (!f.read(reinterpret_cast<char*>(h), 36)) return false;
    uint32_t first;
    uint16_t na;
    std::memcpy(&first, h + 4, 4);
    std::memcpy(&na, h + 32, 2);
    if (!na || na > 16) return false;
    tracks = na;
    uint64_t pos = 36 + 12 * uint64_t(na), psize = first - pos;
    std::vector<uint32_t> ph(3 + na);
    for (int guard = 0; guard < 100000; guard++) {
        if (pos + 12 + 4 * na > size) return false;
        f.seekg(std::streamoff(pos));
        if (!f.read(reinterpret_cast<char*>(ph.data()), std::streamsize(4 * ph.size()))) return false;
        uint64_t o = pos + 12 + 4 * uint64_t(na) + (ph[1] & 0x7FFFFF) - 4 * uint64_t(na);
        std::vector<std::pair<uint64_t, uint32_t>> row(na);
        for (uint32_t t = 0; t < na; t++) {
            uint32_t len = ph[3 + t] & 0x7FFFFF;
            if (o + len > size) return false;
            row[t] = {o, len};
            o += len;
        }
        rows.push_back(std::move(row));
        if (ph[0] == 0) return true;
        pos += psize;
        psize = ph[0];
    }
    return false;
}

// a v2 patch (the audio packet by packet, tools/xmv/audio_patch.py): fits any encode of the English movie with the
// same audio layout (same packets, same audio bytes in each)
bool OpenV2(const std::string& xbox, const std::filesystem::path& english, const std::filesystem::path& patch,
            uint64_t size) {
    std::ifstream f(patch, std::ios::binary);
    uint32_t h[5];
    if (!f.read(reinterpret_cast<char*>(h), 20)) return false;
    uint32_t na = h[2], npk = h[3], n = h[4];
    uint32_t tracks;
    std::vector<std::vector<std::pair<uint64_t, uint32_t>>> rows;
    if (!Layout(english, size, tracks, rows)) {
        LOGI("movie audio: %s unreadable as a movie", english.filename().string().c_str());
        return false;
    }
    if (tracks != na || rows.size() != npk || n > na) {
        LOGI("movie audio: %s does not fit %s (%u tracks, %zu packets; the patch %u, %u): not used",
             patch.filename().string().c_str(), english.filename().string().c_str(), tracks, rows.size(), na, npk);
        return false;
    }
    Patch p;
    std::vector<uint32_t> lens(npk);
    for (uint32_t k = 0; k < n; k++) {
        uint32_t t;
        if (!f.read(reinterpret_cast<char*>(&t), 4) || t >= na) return false;
        if (!f.read(reinterpret_cast<char*>(lens.data()), std::streamsize(4 * npk))) return false;
        size_t start = p.data.size(), total = 0;
        for (uint32_t i = 0; i < npk; i++) {
            if (lens[i] != rows[i][t].second) {
                LOGI("movie audio: %s does not fit %s (packet %u: %u audio bytes, the patch %u): not used",
                     patch.filename().string().c_str(), english.filename().string().c_str(), i, rows[i][t].second,
                     lens[i]);
                return false;
            }
            if (lens[i]) p.runs.push_back({rows[i][t].first, lens[i], start + total});
            total += lens[i];
        }
        p.data.resize(start + total);
        if (!f.read(reinterpret_cast<char*>(p.data.data() + start), std::streamsize(total))) return false;
    }
    std::sort(p.runs.begin(), p.runs.end(), [](const Run& a, const Run& b) { return a.off < b.off; });
    std::lock_guard<std::mutex> l(g_lock);
    g_open[xbox] = std::move(p);
    return true;
}

}  // namespace

// at the open of a movie the game asked for as xbox: true (and the patch kept for its reads) when patch applies to the
// English file english; false otherwise (the game's own file is opened as usual)
bool MovieAudioOpen(const std::string& xbox, const std::filesystem::path& english, const std::filesystem::path& patch) {
    std::error_code ec;
    uint64_t size = std::filesystem::file_size(english, ec);
    if (ec) return false;
    std::ifstream f(patch, std::ios::binary);
    char head[32];
    if (!f.read(head, 32) || std::memcmp(head, "XAPT", 4)) return false;
    uint32_t ver, crc, n;
    uint64_t src;
    std::memcpy(&ver, head + 4, 4);
    std::memcpy(&src, head + 8, 8);
    std::memcpy(&crc, head + 16, 4);
    std::memcpy(&n, head + 28, 4);
    if (ver == 2) return OpenV2(xbox, english, patch, size);
    if (ver != 1 || src != size || n > (1u << 20)) return false;
    // the English file's CRC, once per file (and its size and time) a session
    auto t = std::filesystem::last_write_time(english, ec);
    std::string key = english.string() + "|" + std::to_string(size) + "|" +
                      std::to_string(ec ? 0 : t.time_since_epoch().count());
    uint32_t have;
    {
        std::lock_guard<std::mutex> l(g_lock);
        auto it = g_crc.find(key);
        have = it != g_crc.end() ? it->second : (g_crc[key] = Crc32(english));
    }
    if (have != crc) {
        LOGI("movie audio: %s is for another %s (CRC %08X, the patch's %08X): not used",
             patch.filename().string().c_str(), english.filename().string().c_str(), have, crc);
        return false;
    }
    Patch p;
    p.runs.resize(n);
    size_t total = 0;
    for (uint32_t i = 0; i < n; i++) {
        char e[12];
        if (!f.read(e, 12)) return false;
        std::memcpy(&p.runs[i].off, e, 8);
        std::memcpy(&p.runs[i].len, e + 8, 4);
        if (p.runs[i].off + p.runs[i].len > size) return false;
        p.runs[i].at = total;
        total += p.runs[i].len;
    }
    p.data.resize(total);
    if (!f.read(reinterpret_cast<char*>(p.data.data()), std::streamsize(total))) return false;
    std::sort(p.runs.begin(), p.runs.end(), [](const Run& a, const Run& b) { return a.off < b.off; });
    std::lock_guard<std::mutex> l(g_lock);
    g_open[xbox] = std::move(p);
    return true;
}

// another open of xbox: its patch (if any) no longer applies
void MovieAudioForget(const std::string& xbox) {
    std::lock_guard<std::mutex> l(g_lock);
    g_open.erase(xbox);
}

// a read of xbox: the patch's bytes over [pos, pos + valid)
size_t MovieAudioRead(const std::string& xbox, uint64_t pos, uint8_t* buf, size_t valid) {
    if (!valid) return valid;
    std::lock_guard<std::mutex> l(g_lock);
    if (g_open.empty()) return valid;
    auto it = g_open.find(xbox);
    if (it == g_open.end()) return valid;
    const auto& runs = it->second.runs;
    uint64_t end = pos + valid;
    // the first run ending after pos
    auto r = std::upper_bound(runs.begin(), runs.end(), pos, [](uint64_t p, const Run& a) { return p < a.off; });
    if (r != runs.begin()) --r;
    for (; r != runs.end() && r->off < end; ++r) {
        uint64_t lo = std::max(pos, r->off), hi = std::min(end, r->off + r->len);
        if (lo >= hi) continue;
        std::memcpy(buf + (lo - pos), it->second.data.data() + r->at + (lo - r->off), size_t(hi - lo));
    }
    return valid;
}

}  // namespace dw3
