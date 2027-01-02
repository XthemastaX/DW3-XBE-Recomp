// XL's 5th weapons' own meshes (ids 130-170, mesh indices 0x60-0x88 as XL; the rest: xl_weapons.cpp).
// Data: xl\runan\weapon5.bin (41 XKMD in the pack format of linkdataUS 669: u32 count, u32 sizes, entries from
// ((count + 4) / 4) * 16) and weapon5.xft (their texture: XFTX P8 256 x 1024, XL's 541 in rows 0-511 and 2044 in rows
// 512-639, as XL draws slots 87-127 with one texture spanning both VRAM areas, XL 0x1956F0; the meshes' V is
// normalised to the 1024 rows), both made by tools\xl\models\wconvert.py build (from XL's LINKDAT2 541, 2044-2085).
// - The battle's weapon loader 0xE7510 (called by the battle set-up 0x44E60) reads 669 into the 87 slots at
//   0x59DA50 + i * 0x90 (+0/+4 the texture handle of 668, +8 the mesh, +0x88 the object 0x442E0 builds), then frees
//   the pack. The array ends at 0x5A0B40 (other globals follow), so the 41 more slots are a second array here (one
//   allocation that lives as long as the game; a real Xbox port would put it in .xlweap's BSS). After 0xE7510 the
//   texture goes through the same calls as 0xE7440 (battle heap, 0x824E0 on the manager 0x3ADE68, handle = the
//   counter 0x3ADE90) and the meshes through the same per-slot calls as 0xE7510.
// - The mesh index -> slot mapping is inlined: i < 0x57 slot i, 0x57-0x5E slot 0x56, >= 0x5F none. Hooked at its five
//   copies (0x46010 battle units +0x1150, 0x47100 / 0x4712D event actors +0x1240 / +0x1244 from 0x470E0,
//   0x61710 / 0x6173E the event command 0x616B0) so 0x60-0x88 find the second array; 0x616B0 also clamps its two
//   mesh bytes to 0x5F first (0x616DA), which now lets 0x60-0x88 through.
// - The 5th weapons' info records (.xlweap + 0x1300, 0x38 each, xl_weapons.cpp's kInfo5) carry the 3rd weapon's mesh
//   index in +0x30 (weapons_xbe.py). Set here at each load: 0x60 + c when the meshes are in, else the 3rd's again (read
//   from the stock info 0x266E10 + (0x30 + c) * 0x38), so a failed load shows the 3rd's mesh as before.
// Readers of +0x30 (checked in the code): 0x45FE0 (battle units, through 0xE7400 with the unit's weapon id) and 0x5F3C0
// (event actors given a weapon: 0x617A0 with the event's byte 0x3C08F6; GUESS: the player's weapon id).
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

namespace dw3 {   // src/game/hutao.cpp: the Staff of Homa for Zhao Yun's dragon spears in his Hu Tao costume
bool HuTaoInstalled();
bool HuTaoStaff(const std::vector<uint8_t>*& pack, const std::vector<uint8_t>*& tex);
int HuTaoWeapon(uint32_t unit, uint32_t info, int mesh);
bool HuTaoGhost(const std::vector<uint8_t>*& pack, const std::vector<uint8_t>*& tex);   // Boo Tao, beside her whirlwind
bool KafkaInstalled();   // src/game/kafka.cpp: the katana for Zhen Ji's flutes in her Kafka costume
bool KafkaSword(const std::vector<uint8_t>*& pack, const std::vector<uint8_t>*& tex);
bool KafkaWeapon(uint32_t unit, int mesh);
bool RaidenInstalled();   // src/game/raiden.cpp: Engulfing Lightning for Guan Yu's blades in his Raiden Shogun costume
bool RaidenPole(const std::vector<uint8_t>*& pack, const std::vector<uint8_t>*& tex);
int RaidenWeapon(uint32_t unit, uint32_t info, int mesh);
bool ZiluanInstalled();   // src/game/ziluan.cpp: the Remaster's five swords for Cao Cao's in his Ziluan costume
bool ZiluanSwords(const std::vector<uint8_t>*& pack, const std::vector<uint8_t>*& tex);
int ZiluanWeapon(uint32_t unit, uint32_t info, int mesh);
bool GuinaifenInstalled();   // src/game/guinaifen.cpp: her staff for Ma Chao's spears in his costume, and her firework bomb
bool GuinaifenStaff(const std::vector<uint8_t>*& pack, const std::vector<uint8_t>*& tex);
bool GuinaifenWeapon(uint32_t unit, uint32_t info, int mesh);
void XlBanditNoteActor(uint32_t unit, uint32_t actor);   // src/game/xl_bandit_peasants.cpp: XL 95's defeat scene
}

namespace {
using ::kernel::CallGuest;
using ::kernel::G;
using ::kernel::R32;
using ::kernel::W32;

constexpr uint32_t kFifth = 41, kFirstMesh = 0x60, kSlotSize = 0x90;
constexpr uint32_t kInfo5 = 0x640000 + 0x1300, kInfoSize = 0x38;   // .xlweap INFO5 (weapons_xbe.py)
constexpr uint32_t kStockInfo = 0x266E10;                          // info by model; 3rd weapons at 0x30 + c
constexpr uint32_t kTexMgr = 0x3ADE68, kTexCounter = 0x3ADE90;
constexpr uint32_t kHeapA = 0x8CBF0, kHeapB = 0x8CBE0;   // + 4: the heaps 0xE7440 allocates from / registers with
constexpr uint32_t kHeapAlloc = 0x81530;                 // (heap, align, size)
constexpr uint32_t kTexRegister = 0x824E0;               // (heap, manager, XFTX) -> 1 ok / 0 the manager is full
constexpr uint32_t kMalloc = 0x14F412, kFree = 0x14F3FD; // _aligned_malloc(size, align) / _aligned_free
constexpr uint32_t kBuildSlot = 0x442E0;                 // (slot): +0x88 = 0xDFCD0(+8 mesh, +0 texture)

struct Meshes {
    bool tried = false;
    std::vector<uint8_t> pack, tex;
    uint32_t slots = 0;     // the second slot array (41 x 0x90)
    bool loaded = false;    // this battle's load succeeded
} g_m;

std::vector<uint8_t> ReadRunan(const char* name) {
    std::ifstream f(app::ExeDir() / "xl" / "runan" / name, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

uint32_t R32Host(const std::vector<uint8_t>& p, size_t at) {
    uint32_t v = 0;
    if (at + 4 <= p.size()) std::memcpy(&v, p.data() + at, 4);
    return v;
}

bool PackOk(const std::vector<uint8_t>& p) {
    if (p.size() < 16 || R32Host(p, 0) != kFifth) return false;
    uint64_t at = ((kFifth + 4) / 4) * 16;
    for (uint32_t i = 0; i < kFifth; i++) at += R32Host(p, 4 + 4 * i);
    return at <= p.size();
}

void SetMeshIndices(bool own) {
    for (uint32_t c = 0; c < kFifth; c++) {
        int16_t third = G<int16_t>(kStockInfo + (0x30 + c) * kInfoSize + 0x30);
        G<int16_t>(kInfo5 + c * kInfoSize + 0x30) = own ? int16_t(kFirstMesh + c) : third;
    }
}

// n meshes (the 669 pack format) and their texture into n slots, for this battle
bool LoadSlots(X86Context& ctx, const std::vector<uint8_t>& meshes, const std::vector<uint8_t>& texture, uint32_t slots,
               uint32_t n, const char* what) {
    std::memset(::kernel::HostPtr(slots), 0, n * kSlotSize);

    // the texture, as 0xE7440 does with 668
    uint32_t size = (uint32_t(texture.size()) + 2047) & ~2047u;
    uint32_t buf = CallGuest(ctx, kHeapAlloc, {CallGuest(ctx, kHeapA, {}) + 4, 0x80, size});
    if (!buf) {
        LOGW("xl weapons: no battle heap for the texture of %s", what);
        return false;
    }
    std::memcpy(::kernel::HostPtr(buf), texture.data(), texture.size());
    if (!CallGuest(ctx, kTexRegister, {CallGuest(ctx, kHeapB, {}) + 4, kTexMgr, buf})) {
        LOGW("xl weapons: the texture manager is full, stock meshes for %s", what);
        return false;
    }
    uint32_t handle = R32(kTexCounter);
    W32(kTexCounter, handle + 1);

    // the meshes, as 0xE7510 does with 669 (a copy in a guest buffer, freed after the slots are built)
    uint32_t pack = CallGuest(ctx, kMalloc, {uint32_t(meshes.size()), 0x80});
    if (!pack) {
        LOGW("xl weapons: no memory for the meshes of %s", what);
        return false;
    }
    std::memcpy(::kernel::HostPtr(pack), meshes.data(), meshes.size());
    uint32_t at = pack + ((n + 4) / 4) * 16;
    for (uint32_t c = 0; c < n; c++) {
        uint32_t slot = slots + c * kSlotSize;
        W32(slot, handle);
        W32(slot + 4, 0);   // the handle's high half: cdq of the (small, positive) counter
        W32(slot + 8, at);
        CallGuest(ctx, kBuildSlot, {slot});
        W32(slot + 0x14, 0), W32(slot + 0x18, 0), W32(slot + 0x84, 0);
        at += R32(pack + 4 + 4 * c);
    }
    CallGuest(ctx, kFree, {pack});
    // the pack is gone: the built objects (+0x88) are what the draw uses (0x8BD9B); +8 only tested for non-null
    return true;
}

bool Load(X86Context& ctx) {
    if (!g_m.tried) {
        g_m.tried = true;
        g_m.pack = ReadRunan("weapon5.bin");
        g_m.tex = ReadRunan("weapon5.xft");
        if (!PackOk(g_m.pack) || g_m.tex.size() < 64 || std::memcmp(g_m.tex.data(), "XFTX", 4) != 0) {
            LOGW("xl weapons: weapon5.bin / weapon5.xft missing or malformed in xl\\runan (tools\\xl\\models\\"
                 "wconvert.py build), 5th weapons keep the 3rd's mesh");
            g_m.pack.clear();
            return false;
        }
        g_m.slots = mem::AllocSystem(kFifth * kSlotSize, 16);
        LOGI("xl weapons: 5th weapon mesh slots at %08X", g_m.slots);
    }
    if (g_m.pack.empty() || !g_m.slots) return false;
    return LoadSlots(ctx, g_m.pack, g_m.tex, g_m.slots, kFifth, "the 5th weapons");
}

// the Staff of Homa (two meshes: base, ascended), loaded with the pack there, used by Zhao Yun's Hu Tao costume
uint32_t g_staff_slots = 0;
bool g_staff_loaded = false;
uint32_t g_ghost_slot = 0;   // Boo Tao, with its own texture
bool g_ghost_loaded = false;
uint32_t g_sword_slot = 0, g_sword_count = 0;   // Kafka's katana, the same, then her C6's pistols and bullet
bool g_sword_loaded = false;
void LoadSword(X86Context& ctx) {
    g_sword_loaded = false;
    const std::vector<uint8_t>*pack = nullptr, *tex = nullptr;
    if (!dw3::KafkaSword(pack, tex)) return;
    if (!g_sword_slot) {
        std::memcpy(&g_sword_count, pack->data(), 4);   // (1-16: checked by the pack's loader)
        g_sword_slot = mem::AllocSystem(g_sword_count * kSlotSize, 16);
    }
    g_sword_loaded = g_sword_slot && LoadSlots(ctx, *pack, *tex, g_sword_slot, g_sword_count, "Kafka's katana");
    LOGI("kafka: the katana %s (slot %08X)", g_sword_loaded ? "loaded" : "NOT loaded", g_sword_slot);
}
uint32_t g_pole_slots = 0;   // Engulfing Lightning (base, ascended), the Musou Isshin, the two held at their middle
uint32_t g_pole_count = 0;
bool g_pole_loaded = false;
void LoadPole(X86Context& ctx) {
    g_pole_loaded = false;
    const std::vector<uint8_t>*pack = nullptr, *tex = nullptr;
    if (!dw3::RaidenPole(pack, tex)) return;
    if (!g_pole_slots) g_pole_slots = mem::AllocSystem(5 * kSlotSize, 16);
    g_pole_count = pack->size() >= 4 ? std::min<uint32_t>(5, uint32_t((*pack)[0] | (*pack)[1] << 8)) : 0;   // (an older pack has 3)
    g_pole_loaded = g_pole_slots && g_pole_count >= 3 && LoadSlots(ctx, *pack, *tex, g_pole_slots, g_pole_count, "Engulfing Lightning");
    LOGI("raiden: Engulfing Lightning %s (slots %08X)", g_pole_loaded ? "loaded" : "NOT loaded", g_pole_slots);
}
uint32_t g_zl_slots = 0;   // Ziluan's swords by tier (5)
bool g_zl_loaded = false;
void LoadZiluan(X86Context& ctx) {
    g_zl_loaded = false;
    const std::vector<uint8_t>*pack = nullptr, *tex = nullptr;
    if (!dw3::ZiluanSwords(pack, tex)) return;
    if (!g_zl_slots) g_zl_slots = mem::AllocSystem(5 * kSlotSize, 16);
    g_zl_loaded = g_zl_slots && LoadSlots(ctx, *pack, *tex, g_zl_slots, 5, "Ziluan's swords");
    LOGI("ziluan: his swords %s (slots %08X)", g_zl_loaded ? "loaded" : "NOT loaded", g_zl_slots);
}
constexpr uint32_t kGuinaifenMeshes = 6;   // her staff (two ways round), the bomb, its burst x 3
uint32_t g_gui_slots = 0;
bool g_gui_loaded = false;
void LoadGuinaifen(X86Context& ctx) {
    g_gui_loaded = false;
    const std::vector<uint8_t>*pack = nullptr, *tex = nullptr;
    if (!dw3::GuinaifenStaff(pack, tex)) return;
    if (!g_gui_slots) g_gui_slots = mem::AllocSystem(kGuinaifenMeshes * kSlotSize, 16);
    g_gui_loaded = g_gui_slots && LoadSlots(ctx, *pack, *tex, g_gui_slots, kGuinaifenMeshes, "Guinaifen's staff");
    LOGI("guinaifen: her staff %s (slots %08X)", g_gui_loaded ? "loaded" : "NOT loaded", g_gui_slots);
}
void LoadStaff(X86Context& ctx) {
    g_staff_loaded = false;
    const std::vector<uint8_t>*pack = nullptr, *tex = nullptr;
    if (!dw3::HuTaoStaff(pack, tex)) return;
    if (!g_staff_slots) g_staff_slots = mem::AllocSystem(2 * kSlotSize, 16);
    g_staff_loaded = g_staff_slots && LoadSlots(ctx, *pack, *tex, g_staff_slots, 2, "the Staff of Homa");
    LOGI("hu tao: Staff of Homa %s (slots %08X)", g_staff_loaded ? "loaded" : "NOT loaded", g_staff_slots);
}
void LoadGhost(X86Context& ctx) {
    g_ghost_loaded = false;
    const std::vector<uint8_t>*pack = nullptr, *tex = nullptr;
    if (!dw3::HuTaoGhost(pack, tex)) return;
    if (!g_ghost_slot) g_ghost_slot = mem::AllocSystem(kSlotSize, 16);
    g_ghost_loaded = g_ghost_slot && LoadSlots(ctx, *pack, *tex, g_ghost_slot, 1, "Boo Tao");
    LOGI("hu tao: Boo Tao %s (slot %08X)", g_ghost_loaded ? "loaded" : "NOT loaded", g_ghost_slot);
}
// a unit's weapon mesh that is the staff's or the katana's: its slot (0: not)
uint32_t StaffSlot(uint32_t unit, uint32_t info, uint32_t mesh) {
    if (g_sword_loaded && dw3::KafkaWeapon(unit, int(mesh))) return g_sword_slot;
    if (g_gui_loaded && dw3::GuinaifenWeapon(unit, info, int(mesh))) return g_gui_slots;
    if (const int k = g_pole_loaded ? dw3::RaidenWeapon(unit, info, int(mesh)) : -1; k >= 0) return g_pole_slots + uint32_t(k) * kSlotSize;
    if (const int k = g_zl_loaded ? dw3::ZiluanWeapon(unit, info, int(mesh)) : -1; k >= 0) return g_zl_slots + uint32_t(k) * kSlotSize;
    const int k = g_staff_loaded ? dw3::HuTaoWeapon(unit, info, int(mesh)) : -1;
    return k < 0 ? 0 : g_staff_slots + uint32_t(k) * kSlotSize;
}

// a mesh index of the 5th weapons -> its slot (0: not ours)
uint32_t Slot(uint32_t i) {
    return g_m.loaded && i >= kFirstMesh && i < kFirstMesh + kFifth ? g_m.slots + (i - kFirstMesh) * kSlotSize : 0;
}
// a byte mesh index the event command 0x616B0 may keep (stock: anything above 0x5F becomes 0x5F, none)
uint8_t Clamp(uint8_t i) { return i > 0x5F && !Slot(i) ? 0x5F : i; }
}  // namespace

// Kafka's weapon pack's mesh i (0 the katana): its slot (0: not there)
namespace dw3 {
uint32_t HuTaoGhostMesh() { return g_ghost_loaded ? g_ghost_slot : 0; }
uint32_t KafkaMesh(uint32_t i) { return g_sword_loaded && i < g_sword_count ? g_sword_slot + i * kSlotSize : 0; }
uint32_t RaidenMesh(uint32_t i) { return g_pole_loaded && i < g_pole_count ? g_pole_slots + i * kSlotSize : 0; }   // (2 the sword)
uint32_t GuinaifenMesh(uint32_t i) { return g_gui_loaded && i < kGuinaifenMeshes ? g_gui_slots + i * kSlotSize : 0; }
// a hand's mesh (actor +0x1240 / +0x1244) that is one of the costumes' own weapons (src/game/weapon_guard.cpp)
// 0: not one; 1 Kafka's, 2 the Raiden Shogun's, 3 Ziluan's, 4 Hu Tao's, 5 the Ma Chao costume's
int CostumeWeaponSlot(uint32_t m) {
    auto in = [m](bool loaded, uint32_t first, uint32_t n) { return loaded && first && m >= first && m < first + n * kSlotSize; };
    if (!m) return 0;
    if (in(g_sword_loaded, g_sword_slot, g_sword_count)) return 1;
    if (in(g_pole_loaded, g_pole_slots, g_pole_count)) return 2;
    if (in(g_zl_loaded, g_zl_slots, 5)) return 3;
    if (in(g_staff_loaded, g_staff_slots, 2) || in(g_ghost_loaded, g_ghost_slot, 1)) return 4;
    if (in(g_gui_loaded, g_gui_slots, kGuinaifenMeshes)) return 5;
    return 0;
}
}  // namespace dw3

// [[hook]] at 0x44E72, the battle set-up 0x44E60 creating the texture manager 0x3ADE68 (0x82670(heap, manager,
// textures 0x28, sets 0x28)): 0x30 each. The 5th weapons' texture is one more set, registered early (right after the
// weapons' own), so without room a full battle would lose its last model texture instead. GUESS: 40 had little
// margin; nothing else sizes by it (the manager allocates both arrays from these counts, 0x82670)
void Dw3XlWeaponTexRoom(X86Context& ctx, uint8_t* base) {
    (void)base;
    for (uint32_t a : {ctx.esp + 8, ctx.esp + 12})
        if (R32(a) == 0x28) W32(a, 0x30 + (dw3::HuTaoInstalled() ? 3 : 0) + (dw3::KafkaInstalled() ? 2 : 0) + (dw3::RaidenInstalled() ? 2 : 0) + (dw3::ZiluanInstalled() ? 2 : 0) + (dw3::GuinaifenInstalled() ? 2 : 0));   // (one more each)
}

// [[hook]] at 0xE75CE, the end of the weapon loader 0xE7510 (669 in its slots, the pack freed): the 5th weapons'
// texture and meshes into the second slot array, and their info's mesh index to match
void Dw3XlWeaponMeshesLoad(X86Context& ctx, uint8_t* base) {
    (void)base;
    g_m.loaded = Load(ctx);
    SetMeshIndices(g_m.loaded);
    LOGI("xl weapons: 5th weapon meshes %s", g_m.loaded ? "loaded" : "not loaded (3rd weapon meshes shown)");
    LoadStaff(ctx);
    LoadGhost(ctx);
    LoadSword(ctx);
    LoadPole(ctx);
    LoadZiluan(ctx);
    LoadGuinaifen(ctx);
}

// [[hook]] at 0x46010, 0x45FE0 (a battle unit's weapon, unit +0x1150), ecx = the info's mesh index (esi the drawn
// actor + 0xF0, whose unit is at the actor's + 0xB8; eax the weapon's info); on_true 0x46034
bool Dw3XlWeaponMeshUnit(X86Context& ctx, uint8_t* base) {
    (void)base;
    dw3::XlBanditNoteActor(R32(ctx.esi - 0xF0 + 0xB8), ctx.esi - 0xF0);
    uint32_t s = StaffSlot(R32(ctx.esi - 0xF0 + 0xB8), ctx.eax, ctx.ecx);
    if (!s) s = Slot(ctx.ecx);
    if (s) ctx.ecx = s;
    return s != 0;
}
// [[hook]] at 0x47100, 0x470E0 (an event actor's right hand +0x1240), eax = the index (edi the
// source unit); on_true 0x47123
bool Dw3XlWeaponMeshActorA(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t s = StaffSlot(ctx.edi, 0, ctx.eax);
    if (!s) s = Slot(ctx.eax);
    if (s) ctx.eax = s;
    return s != 0;
}
// [[hook]] at 0x4712D, the same for the left hand +0x1244; on_true 0x47150
bool Dw3XlWeaponMeshActorB(X86Context& ctx, uint8_t* base) { return Dw3XlWeaponMeshActorA(ctx, base); }
// [[hook]] at 0x61710, the event command 0x616B0 (+0x1240), ecx = the index; on_true 0x61734
bool Dw3XlWeaponMeshEventA(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t s = StaffSlot(0, 0, ctx.ecx);
    if (!s) s = Slot(ctx.ecx);
    if (s) ctx.ecx = s;
    return s != 0;
}
// [[hook]] at 0x6173E, the same for +0x1244; on_true 0x6174F (mov [eax + 0x1244], ecx; pop ebx; pop ebp; ret)
bool Dw3XlWeaponMeshEventB(X86Context& ctx, uint8_t* base) { return Dw3XlWeaponMeshEventA(ctx, base); }
// [[hook]] at 0x616DA, 0x616B0's clamp of its two mesh bytes (bl, [ebp + 8]) to 0x5F: 0x60-0x88 kept while loaded
// (they are stored in the actor's +0x290 / +0x291 and come back through 0x47190 -> 0x470E0); on_true 0x616EB
bool Dw3XlWeaponMeshClamp(X86Context& ctx, uint8_t* base) {
    (void)base;
    G<uint8_t>(ctx.ebp + 8) = Clamp(G<uint8_t>(ctx.ebp + 8));
    ctx.ebx = (ctx.ebx & ~0xFFu) | Clamp(uint8_t(ctx.ebx));
    return true;
}
