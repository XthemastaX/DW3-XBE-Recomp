// XL's forces past the Xbox's 0-20 (XTREME only): 21 Diao Chan's, 22 Lu Bu's, 23 / 24 two more Nanman Forces (XL's
// name table SLUS file 0x153604 - 21 * 4; tools\xl\port_musou_battles.py keeps them in the stage data as XL has them).
// The Xbox's places that show a force:
// - the stage select's side names: a picture row per force (1270 picture 11, v = force * 32 at 0xCFBC8): the overlay's
//   1270 has XL's picture with rows for 21-24 (port_musou_battles.py force_names);
// - its text names, {English, Japanese} pointers per force at 0x237D68 (entries 18-20 Bandits / Rogues / Pirates, then
//   other strings), read at 0x2303D (Unit Info), 0x2ABDB, 0x2AD06, 0x2AE54 (Preparation), 0xB269D, 0xB26EC (results):
//   for 21-24 XL's names here;
// - the end-of-battle banners (0x57411: 9-sector blocks force "<force> Triumphant" and force + 0x12 "<force>
//   Defeated" of file 1271, read at 0x57497): for 21 / 22 XL's own (XL 2036 blocks 0x13 / 0x12 Triumphant, 0x27 / 0x26
//   Defeated, xl\runan\force_banners.bin), for 23 / 24 the Nanman's (6);
// - its emblem (0x7FC20 type 1): forces from 0x15 on get the generic one there (as for 18-20).
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

#include "app/app.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
bool PackChanged(uint32_t& seen);   // src/game/lang_german.cpp: a pack switched since seen (seen updated)
}
namespace dw3 {
bool XlXtreme();   // src/game/xl_mode.cpp
const char* GermanFormat(const char* en);   // src/game/lang_german.cpp
std::filesystem::path XlRunanFile(const char* name);   // src/game/lang_german.cpp: a pack's copy, if any
}

namespace {

constexpr const char* kNames[4] = {"Diao Chan's Forces", "Lu Bu's Forces", "Nanman Forces", "Nanman Forces"};
uint32_t g_names[4] = {};   // guest copies

// the guest string for force f (21-24), 0 for others or with XL's stages off
uint32_t Name(uint32_t f) {
    if (f < 21 || f > 24 || !dw3::XlXtreme()) return 0;
    static uint32_t seen = 0;
    if (dw3::PackChanged(seen))   // (a pack switched)
        for (uint32_t& n : g_names) n = 0;
    uint32_t& p = g_names[f - 21];
    if (!p) {
        p = mem::AllocSystem(32, 16);
        const char* n = dw3::GermanFormat(kNames[f - 21]);   // (German with the pack active)
        size_t len = std::strlen(n) < 31 ? std::strlen(n) : 31;
        if (p) std::memcpy(::kernel::HostPtr(p), n, len), ::kernel::G<uint8_t>(p + uint32_t(len)) = 0;
    }
    return p;
}

std::vector<uint8_t>& Banners() {
    // (with 日本語 the Japanese XL disc's, with a slot pack its menus' copy: read again when the pack switches)
    static std::vector<uint8_t> d;
    static uint32_t seen = 0;
    static bool read = false;
    if (dw3::PackChanged(seen) || !read) {
        read = true;
        std::ifstream f(dw3::XlRunanFile("force_banners.bin"), std::ios::binary);
        d.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    }
    return d;
}

uint32_t g_banner_force = 0;   // the battle-end banner's force when it is one of XL's 21 / 22 (else 0)

}  // namespace

// XL's force f's name (21-24, in the pack's language), 0 for others (src/game/lang_german.cpp's 日本語 header)
namespace dw3 {
uint32_t XlForceName(uint32_t f) { return Name(f); }
}

// [[hook]] at 0x23044 (eax = the name of force edx), 0x2ABE2 (edx, force ecx), 0x2AD0D (edx, force eax), 0x2AE5B (ecx,
// force eax), 0xB26A4 (edx, force ebx), 0xB26F3 (ecx, force ebx): the name just read from 0x237D68
void Dw3XlForceName23044(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (uint32_t p = Name(ctx.edx)) ctx.eax = p;
}
void Dw3XlForceName2ABE2(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (uint32_t p = Name(ctx.ecx)) ctx.edx = p;
}
void Dw3XlForceName2AD0D(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (uint32_t p = Name(ctx.eax)) ctx.edx = p;
}
void Dw3XlForceName2AE5B(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (uint32_t p = Name(ctx.eax)) ctx.ecx = p;
}
void Dw3XlForceNameB26A4(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (uint32_t p = Name(ctx.ebx)) ctx.edx = p;
}
void Dw3XlForceNameB26F3(X86Context& ctx, uint8_t* base) {
    (void)base;
    // ebx is overwritten at this instruction (mov ebx, [esp + 0x44]); the force is still in ebx here
    if (uint32_t p = Name(ctx.ebx)) ctx.ecx = p;
}

// [[hook]] at 0x57422, eax = the force of the end-of-battle banners (side 0's, 0x86520(0)), push 0 still on the stack:
// the list (4 entries, [esp + 0x10] .. here) gets entry 0 = the force (1271 block 0-0x11 "<force> Triumphant", the
// win) at 0x5741E and entry 1 = eax + 0x12 ("<force> Defeated", the loss) next. 21 / 22 read another force's blocks
// (Allied, 1), replaced after the reads by XL's; 23 / 24 the Nanman's (6). Both entries, as XL's 2036 holds both kinds.
void Dw3XlForceBanner(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_banner_force = 0;
    if (!dw3::XlXtreme() || ctx.eax < 21 || ctx.eax > 24) return;
    uint32_t& win = *reinterpret_cast<uint32_t*>(::kernel::HostPtr(ctx.esp + 0x10));
    if (win != ctx.eax) return;   // not the frame expected
    if (ctx.eax >= 23) {
        ctx.eax = win = 6;
        return;
    }
    if (Banners().size() == 4 * 9 * 2048) g_banner_force = ctx.eax, ctx.eax = win = 1;
}

// [[hook]] at 0x5749F, a banner's 9 sectors read (eax = the buffer, ebx = the list entry: 0 the force's Triumphant,
// 1 its Defeated): XL's block (force_banners.bin: Triumphant 21, 22, then Defeated 21, 22)
void Dw3XlForceBannerRead(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!g_banner_force || ctx.ebx > 1 || !ctx.eax) return;
    const auto& d = Banners();
    std::memcpy(::kernel::HostPtr(ctx.eax), d.data() + (2 * ctx.ebx + g_banner_force - 21) * 9 * 2048, 9 * 2048);
    LOGI("xl forces: the end banner %s of force %u is XL's", ctx.ebx ? "Defeated" : "Triumphant", g_banner_force);
    if (ctx.ebx == 1) g_banner_force = 0;
}
