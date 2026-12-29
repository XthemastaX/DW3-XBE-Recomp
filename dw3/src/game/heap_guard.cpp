// Heap guard for the game's contiguous heap (0x423858: textures, models and other GPU data; 17.75 MB from
// D3D_AllocContiguousMemory at boot, 0x13C10).
//
// The allocator (0x81490 walk, 0x81530 / 0x81560 allocate, 0x81590 free, 0x815D0 init) keeps one circular list of
// 16-byte headers in address order: +0 prev, +4 next, +8 the block's size in 16-byte units, +C the free units after
// it; the heap object holds +8 the first sentinel, +C the last, +10 the rover the next allocation starts from. Nothing
// checks the headers, so code that writes past the end of its block overwrites the next block's header and the next
// allocation that walks over it reads a wild pointer (2026-11-07, modtest dw3_127.log: 0x81490 reading C37A0008 while
// loading the second battle; the header held floats, -250.0 / ~500 / -2175.0, a position written past some block).
//
// So before each allocation and free the list is checked against a shadow of every block (seeded from the list the
// first time, then kept by the allocate / free hooks). A broken list is logged with who owns the damaged block and the
// block before it (the likely overrunner: guest return addresses from its allocation), then its headers are written
// back from the shadow and the game goes on. A free of a block the heap does not hold (a double free) is logged and
// skipped. A list that is consistent but differs from the shadow (code that edits it some other way) resyncs the
// shadow instead. Heap use from more than one guest thread is logged once (the guest's threads run on several cores
// here, unlike the console's one CPU; see scratch_stack.cpp).
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <map>
#include <mutex>

#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace {

using ::kernel::R32;
using ::kernel::W32;

constexpr uint32_t kHeap = 0x423858;
constexpr uint32_t kCodeLo = 0x11000, kCodeHi = 0x158000;   // default.xbe's game code (the XDK libraries after)
constexpr int kSites = 4;

struct Block {
    uint32_t used = 0;               // size in 16-byte units (header +8)
    uint32_t site[kSites] = {};      // guest return addresses at its allocation (0: from before the guard)
};

std::recursive_mutex g_lock;
std::map<uint32_t, Block> g_blocks;   // header address -> block, the two sentinels included
bool g_seeded = false;
void* g_thread = nullptr;             // the first guest thread to use the heap
bool g_thread_logged = false;
int g_repairs = 0;
int g_double_frees = 0;
int g_resyncs = 0;

// guest return addresses on the stack (a call rel32 just before each)
void Sites(const X86Context& ctx, uint32_t* out) {
    int n = 0;
    for (uint32_t i = 0; i < 96 && n < kSites; i++) {
        uint32_t v = R32(ctx.esp + 4 * i);
        if (v >= kCodeLo + 5 && v < kCodeHi && ::kernel::G<uint8_t>(v - 5) == 0xE8) out[n++] = v;
    }
}

const char* SiteText(const uint32_t* s, char* buf, size_t size) {
    if (!s[0]) {
        std::snprintf(buf, size, "(allocated before the guard)");
        return buf;
    }
    int at = 0;
    for (int i = 0; i < kSites && s[i]; i++)
        at += std::snprintf(buf + at, size - size_t(at), "%s%05X", i ? " < " : "from ", s[i]);
    return buf;
}

uint32_t First() { return R32(kHeap + 8); }
uint32_t Last() { return R32(kHeap + 0xC); }

// the list as the game would walk it: every link inside the heap, in address order, consistent both ways
bool ListOk(size_t* count = nullptr) {
    uint32_t first = First(), last = Last();
    if (!first || last <= first || (first | last) & 0xF) return false;
    uint32_t b = first, steps = 0, limit = (last - first) / 16 + 2;
    uint32_t rover = R32(kHeap + 0x10);
    bool rover_seen = rover == last;
    while (b != last) {
        rover_seen = rover_seen || b == rover;
        uint32_t next = R32(b + 4), used = R32(b + 8), free = R32(b + 0xC);
        if (next <= b || next > last || next & 0xF || R32(next) != b) return false;
        if (free != ((next - b) >> 4) - used - 1 || used >= limit) return false;
        if (++steps > limit) return false;
        b = next;
    }
    if (R32(last + 4) != first || R32(first) != last) return false;
    if (count) *count = size_t(steps) + 1;
    return rover_seen;   // the next allocation starts at the rover: it must be a block of the list
}

void Seed() {
    g_blocks.clear();
    uint32_t first = First(), last = Last();
    for (uint32_t b = first;;) {
        g_blocks[b].used = R32(b + 8);
        if (b == last) break;
        b = R32(b + 4);
    }
    g_seeded = true;
}

// the headers the shadow says the list has; returns the headers written back
int Rebuild() {
    int fixed = 0;
    uint32_t first = First(), last = Last();
    for (auto it = g_blocks.begin(); it != g_blocks.end(); ++it) {
        uint32_t b = it->first;
        auto nx = std::next(it);
        uint32_t next = nx == g_blocks.end() ? first : nx->first;
        uint32_t prev = it == g_blocks.begin() ? last : std::prev(it)->first;
        uint32_t used = it->second.used;
        uint32_t free = b == last ? 0 : ((next - b) >> 4) - used - 1;
        uint32_t want[4] = {prev, next, used, free}, have[4];
        std::memcpy(have, ::kernel::HostPtr(b), 16);
        if (std::memcmp(want, have, 16) == 0) continue;
        fixed++;
        if (g_repairs + fixed <= 8) {
            char own[96], before[96];
            const Block* pblk = it == g_blocks.begin() ? nullptr : &std::prev(it)->second;
            uint32_t pb = pblk ? std::prev(it)->first : 0;
            uint32_t pend = pblk ? pb + 16 + 16 * pblk->used : 0;
            float f[4];
            std::memcpy(f, have, 16);
            LOGE("heap guard: header %08X overwritten: %08X %08X %08X %08X (as floats %g %g %g %g), should be %08X %08X "
                 "%08X %08X; its block %s",
                 b, have[0], have[1], have[2], have[3], f[0], f[1], f[2], f[3], prev, next, used, free,
                 SiteText(it->second.site, own, sizeof(own)));
            if (pb)
                LOGE("heap guard:   the block before it, %08X..%08X (%u bytes, %u bytes of free space after it), %s",
                     pb + 16, pend, (pend - pb - 16), (b - pend), SiteText(pblk->site, before, sizeof(before)));
        }
        std::memcpy(::kernel::HostPtr(b), want, 16);
    }
    uint32_t rover = R32(kHeap + 0x10);
    if (!g_blocks.count(rover)) W32(kHeap + 0x10, first);
    return fixed;
}

// before the allocator walks or unlinks: the list checked, repaired from the shadow when broken
void Check(X86Context& ctx, const char* what) {
    void* me = ::kernel::Current();
    if (!g_thread) g_thread = me;
    if (me != g_thread && !g_thread_logged) {
        g_thread_logged = true;
        uint32_t s[kSites] = {};
        Sites(ctx, s);
        char buf[96];
        LOGW("heap guard: the contiguous heap used from a second guest thread (%s, %s)", what,
             SiteText(s, buf, sizeof(buf)));
    }
    if (!g_seeded) {
        if (ListOk()) {
            Seed();
            LOGI("heap guard: watching the contiguous heap (%zu blocks)", g_blocks.size());
        }
        return;
    }
    size_t count = 0;
    if (ListOk(&count)) {
        // consistent: the shadow should hold as many blocks (else something edits the list another way: follow it)
        if (count != g_blocks.size()) {
            if (g_resyncs++ < 4)
                LOGW("heap guard: %zu blocks in the list, %zu in the shadow (%s); following the list", count,
                     g_blocks.size(), what);
            Seed();
        }
        return;
    }
    int fixed = Rebuild();
    g_repairs += fixed;
    if (ListOk()) {
        uint32_t s[kSites] = {};
        Sites(ctx, s);
        char buf[96];
        LOGE("heap guard: %d header(s) repaired before %s (%s); %d so far", fixed, what, SiteText(s, buf, sizeof(buf)),
             g_repairs);
        return;
    }
    // the shadow does not describe this heap: follow the game's list again (it is broken; nothing better to do)
    LOGE("heap guard: the contiguous heap is broken and the shadow does not repair it (%s)", what);
    g_seeded = false;
}

// the list consistent but the block the game frees is not in the shadow: the shadow is stale (resync) or the block is
// not the heap's (a double free)
bool InList(uint32_t b) {
    uint32_t first = First(), last = Last();
    for (uint32_t x = first;; x = R32(x + 4)) {
        if (x == b) return true;
        if (x == last) return false;
    }
}

}  // namespace

bool LoaderFreeSwap(X86Context& ctx);   // (below: the battle loader's buffer)

// [[hook]] at 0x81490 (entry; [esp + 4] the heap): an allocation about to walk the list (from 0x81530, 0x81560 and
// 0x10C780)
// The walk is next-fit: it starts at the rover (+0x10, the last block it made) and takes the first gap that fits.
// Over a session that scatters blocks through the heap: after a Musou ending (13 MB, freed) the rover sat ~7 MB in,
// and a LANGUAGE switch's pictures (the texture pool, 0xECA70 -> 0xD91B0, 2.5 MB) went there, so the next ending's
// 13 MB found 8 MB in one piece and was skipped (dw3_378.log, 3 Dec: the celebration with 中文 PS2 after a switch).
// Here the walk starts at the first block (first-fit): blocks gather low and the top stays whole for the big ones.
void Dw3HeapGuardAlloc(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (R32(ctx.esp + 4) != kHeap) return;
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    Check(ctx, "an allocation");
    if (g_seeded && First()) W32(kHeap + 0x10, First());
}

// [[hook]] at 0x81520, the walk's `ret` with the new block (eax = its header; [esp + 4] the heap)
void Dw3HeapGuardAllocDone(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (R32(ctx.esp + 4) != kHeap || !ctx.eax) return;
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    if (!g_seeded) return;
    Block& b = g_blocks[ctx.eax];
    b = Block{};
    b.used = R32(ctx.eax + 8);
    Sites(ctx, b.site);
}

// [[hook]] at 0x81590 (entry; [esp + 4] the heap, [esp + 8] the data; on_true "ret"): a free; a block the heap does not
// hold is skipped
bool Dw3HeapGuardFree(X86Context& ctx, uint8_t* base) {
    (void)base;
    LoaderFreeSwap(ctx);   // (the battle loader freeing our buffer: its own block)
    if (R32(ctx.esp + 4) != kHeap) return false;
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    Check(ctx, "a free");
    if (!g_seeded) return false;
    uint32_t b = R32(ctx.esp + 8) - 16;
    if (b == First() || b == Last()) return true;   // the sentinels are never freed
    auto it = g_blocks.find(b);
    if (it != g_blocks.end()) {
        g_blocks.erase(it);
        return false;
    }
    if (InList(b)) {   // the shadow missed it: take the list's word for it
        if (g_resyncs++ < 4) LOGW("heap guard: block %08X freed but not in the shadow; following the heap's list", b);
        Seed();
        g_blocks.erase(b);
        return false;
    }
    uint32_t s[kSites] = {};
    Sites(ctx, s);
    char buf[96];
    if (g_double_frees++ < 8)
        LOGE("heap guard: free of %08X, not a block of the contiguous heap (freed twice?), skipped; %s", b + 16,
             SiteText(s, buf, sizeof(buf)));
    return true;
}

// [[hook]] at 0x3A551 in the battle loader (0x3A4B0), `call 0x8CC50` with esi = its file buffer just pushed (on_true
// 0x3A556, past the call): the game's own double free. 0x3A4B0 reads a file into a block of the contiguous heap
// (0x81530 on 0x423858 at 0x3A4EF / 0x3A529, kept at [esp + 0x18]), frees it here through the general heap's free
// (0x8CC50 = 0x81590 on 0x423884), goes on reading it (esi + 0xC...), and frees it again at its end through the
// contiguous heap (0x3A6C9 / 0x3A745 / 0x3A8A2 / 0x3A929). The first free unlinks the block but leaves the contiguous
// heap's rover on it; the second unlinks it again with stale links. Usually harmless by luck, now and then it tangles
// the list and a later allocation walks into another block's data (dw3_127.log: 0x81490 reading C37A0008 while
// loading a battle; dw3_129.log: the guard caught it at every battle load). The block is freed once, at the end.
namespace {
constexpr uint32_t kLoaderPad = 64;
uint32_t g_loader_buf = 0, g_loader_cap = 0;   // our buffer (low memory), its size
uint32_t g_loader_size = 0;                     // the file's size this load
uint32_t g_loader_block = 0;                    // the game's own block, freed in place of ours
bool g_loader_live = false;
}
void LoaderPadCheck();   // (below)
bool Dw3LoaderBufferFree(X86Context& ctx, uint8_t* base) {
    (void)base;
    LoaderPadCheck();
    uint32_t p = R32(ctx.esp);
    if (g_loader_live && p == g_loader_buf) return true;   // our buffer: the loader frees its block at its end
    uint32_t first = First(), last = Last();
    return p > first && p < last;   // a block of the contiguous heap: leave it to the loader's own free
}

// The loader's buffer at the size it reads (the user 4 Dec 2026: the battle HUD drawn red and doubled, then horses red
// and their cutscenes broken). 0x3A4B0 allocates its buffer with the raw-sector table's count as BYTES (0x3A4E2 /
// 0x3A51C, 0x81530 rounds it to 16) but reads that many SECTORS into it (0x32F90 -> 0x325E0: count << 11 bytes; the
// table holds {first sector, sector count}, e.g. map 0's 0x16F = file 685's 367 sectors). So every battle load wrote
// up to 2047/2048 of the file past its block: harmless while free heap followed it (the console, and here until 4 Dec),
// textures' and palettes' blocks overwritten once live blocks sat there (dw3_416.log: a 68-sector cb2 into a 68-byte
// block, 5 headers over 126 KB repaired; the HUD palette 0x81C5B480 and the horses' textures holding the file's
// floats). The first fix allocated the block at count * 2048: the read was whole, but the block (458 KB for map 1)
// sat between the stage's blocks until the loader freed it, a hole that left the event scenes too little room in one
// piece (dw3_417.log: meeting and defeat scenes drawn as sky and subtitles only). So the game's block stays as small
// as it asks for, and the file is read into a buffer of our own outside the contiguous heap (kept, grown when a file
// is bigger; + 64 bytes, zeroed: what is written past the file is logged). The loader's two frees of it (0x3A551
// through the general heap, skipped; its end, 0x81590 on the contiguous heap) are given the game's block instead.
// [[hook]] at 0x3A4E8 / 0x3A522, `push ecx` (the buffer's size: the raw-sector table's sector count) before 0x81530
void Dw3LoaderPad(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_loader_size = ctx.ecx << 11;   // (sectors: what 0x32F90 reads)
}
// [[hook]] at 0x3A4F4 / 0x3A52E, the game's block allocated (eax): the read goes to our buffer instead
void Dw3LoaderPadClear(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!ctx.eax) return;   // (the game's own handling of a failed allocation)
    uint32_t need = g_loader_size + kLoaderPad;
    if (need > g_loader_cap) {
        uint32_t at = 0, size = (need < 0x100000u ? 0x100000u : need + 0xFFFFu) & ~0xFFFFu;
        uint32_t st = mem::AllocateVirtual(at, size, mem::kMemReserve | mem::kMemCommit, 4 /* PAGE_READWRITE */);
        if (st != 0 || !at) {
            LOGE("heap guard: no memory for the loader's buffer (%u bytes, %08X): read into the game's block", need, st);
            g_loader_live = false;
            return;
        }
        g_loader_buf = at;   // (an older, smaller one is left: a few at most)
        g_loader_cap = size;
        LOGI("heap guard: the loader reads into %08X (%u bytes) outside the contiguous heap", at, size);
    }
    std::memset(::kernel::HostPtr(g_loader_buf + g_loader_size), 0, kLoaderPad);
    g_loader_block = ctx.eax;
    g_loader_live = true;
    ctx.eax = g_loader_buf;
}
void LoaderPadCheck() {
    if (!g_loader_live) return;
    const uint8_t* pad = static_cast<const uint8_t*>(::kernel::HostPtr(g_loader_buf + g_loader_size));
    int last = -1;
    for (int i = 0; i < int(kLoaderPad); i++)
        if (pad[i]) last = i;
    static int logged = 0;
    if (last >= 0 && logged++ < 16) {
        float f[4];
        std::memcpy(f, pad, sizeof(f));
        LOGW("heap guard: the loader's buffer %08X (%u bytes) written %d bytes past its read size: %g %g %g %g ...",
             g_loader_buf, g_loader_size, last + 1, f[0], f[1], f[2], f[3]);
    }
}
// our buffer handed to a free (0x81590's [esp + 8]): the game's block in its place
bool LoaderFreeSwap(X86Context& ctx) {
    if (!g_loader_live || R32(ctx.esp + 8) != g_loader_buf) return false;
    W32(ctx.esp + 8, g_loader_block);
    g_loader_live = false;
    return true;
}

// [[hook]] at 0x815D0 (entry; [esp + 4] the heap): the heap set up (again): the shadow starts over
void Dw3HeapGuardInit(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (R32(ctx.esp + 4) != kHeap) return;
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    g_seeded = false;
    g_blocks.clear();
}

// The contiguous heap's blocks of 64 KB and more, with their allocation sites, and the largest free gap (logged by
// src/game/oped_trace.cpp when the Musou ending's 13 MB doesn't fit)
void HeapGuardDump(const char* why) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    uint32_t used = 0, largest_free = 0, n = 0;
    for (uint32_t h = First(), k = 0; h && k < 100000; h = R32(h + 4), k++) {
        uint32_t units = R32(h + 8), free_units = R32(h + 0xC);
        used += units * 16;
        if (free_units * 16 > largest_free) largest_free = free_units * 16;
        if (units * 16 >= 0x10000) {
            auto it = g_blocks.find(h);
            uint32_t s[kSites] = {};
            if (it != g_blocks.end()) std::memcpy(s, it->second.site, sizeof(s));
            LOGI("heap dump: block %08X %u KB, allocated from %05X %05X %05X %05X", h, units * 16 / 1024, s[0], s[1],
                 s[2], s[3]);
            n++;
        }
        if (h == Last()) break;
    }
    LOGW("heap dump (%s): %u KB used, largest free gap %u KB, %u blocks of 64 KB or more", why, used / 1024,
         largest_free / 1024, n);
}
