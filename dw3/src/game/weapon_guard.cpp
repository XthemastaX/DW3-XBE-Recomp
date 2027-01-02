// The costumes' own weapons (Kafka's katana, the Raiden Shogun's polearm, Ziluan's swords, Hu Tao's staff) stay with the
// costume. Each costume gives its weapon by the unit (StaffSlot in src/game/xl_weapon_meshes.cpp: the unit's officer and
// the mesh asked for), but a scene may draw someone else with the player's unit: XL 95's Peasant
// (src/game/xl_bandit_peasants.cpp) and Guan Du's Liu Bei and Yuan Shao (X, 20 Dec) held the player's weapon.
//
// The game draws nearby units with a pool of actors (an actor's unit +0xB8 changes as units come and go), so "a unit's
// own actor" means nothing (the first try, 20 Dec, took the bodyguard Raiden's polearm). What an actor is drawn as is
// its model: actor +0xCC points at the battle's model slot (0x3AF770 + 0x90 * i), whose officer type is at
// 0x3946F0 + i (log dw3_584: Kafka's actor slot 15 type 30, the Raiden Shogun's slot 14 type 1).
// - Each frame (0x74CC8, after the costumes' own hand hooks) an actor holding a costume's weapon in either hand
//   (+0x1240 / +0x1244) while drawn as another officer has the hand emptied, and given back once the same actor, still
//   with the same unit, is drawn as the costume's officer again (a scene that drew her actor as another officer ends).
//   Kafka: Zhen Ji (30), the Raiden Shogun: Guan Yu (1), Ziluan: Cao Cao (0xB), Hu Tao: Zhao Yun (0), Ma Chao's: himself (19).
// - An actor whose +0xCC is not a model slot is left alone (logged): nothing to tell what it is drawn as.
// An actor without a unit (an event actor: +0xB8 = 0) is left alone: its weapon came from the scene itself.
#include <cstdint>
#include <set>
#include <unordered_map>

#include "core/log.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"

namespace dw3 {
int CostumeWeaponSlot(uint32_t mesh);   // src/game/xl_weapon_meshes.cpp: 0 not one, 1 Kafka, 2 Raiden, 3 Ziluan, 4 Hu Tao, 5 Ma Chao's costume
}  // namespace dw3

namespace {
constexpr uint32_t kHand[2] = {0x1240, 0x1244};
constexpr const char* kWho[6] = {"", "Kafka's", "the Raiden Shogun's", "Ziluan's", "Hu Tao's", "Guinaifen's"};
constexpr int kType[6] = {-1, 30, 1, 0xB, 0, 19};   // the officer type each costume is drawn as
struct Taken { uint32_t unit = 0; uint32_t hand[2] = {0, 0}; };
std::unordered_map<uint32_t, Taken> g_taken;   // actor -> the weapons taken from its hands
std::set<uint64_t> g_seen;                     // (kind, node count, model slot) already logged
int g_logs = 0;
constexpr int kMaxLogs = 60;

// the model slot an actor is drawn with (actor +0xCC) and its officer type; -1: not a model slot
void ModelSlot(uint32_t actor, int& slot, int& type) {
    const uint32_t v = ::kernel::R32(actor + 0xCC);
    slot = type = -1;
    if (v >= 0x3AF770 && v < 0x3AF770 + 0x90 * 0x40 && (v - 0x3AF770) % 0x90 == 0)
        slot = int((v - 0x3AF770) / 0x90), type = ::kernel::G<uint8_t>(0x3946F0 + uint32_t(slot));
}
}  // namespace

// [[hook]] at 0x74CC8: all of an actor's local matrices made (edi the actor), before its weapons are drawn
void Dw3WeaponGuard(X86Context& ctx, uint8_t* base) {
    (void)base;
    using ::kernel::G;
    using ::kernel::R32;
    using ::kernel::W32;
    const uint32_t actor = ctx.edi;
    if (!actor) return;
    const uint32_t unit = R32(actor + 0xB8), set = R32(actor + 0xBC);
    if (!unit || !set) return;
    const int nodes = G<uint16_t>(set + 0x14);
    int slot, type;
    ModelSlot(actor, slot, type);

    // its weapons back: the same unit, drawn on the costume's skeleton again
    if (auto t = g_taken.find(actor); t != g_taken.end()) {
        if (t->second.unit != unit) {
            g_taken.erase(t);   // the actor now draws another unit
        } else {
            bool back = false;
            for (int h = 0; h < 2; h++) {
                const uint32_t m = t->second.hand[h];
                if (m && type >= 0 && type == kType[dw3::CostumeWeaponSlot(m)] && R32(actor + kHand[h]) == 0) W32(actor + kHand[h], m), back = true;
            }
            if (back) {
                if (g_logs < kMaxLogs) g_logs++, LOGI("weapon guard: actor %08X (unit %08X) drawn as the costume's officer again (type %d): its weapon back", actor, unit, type);
                g_taken.erase(t);
            }
        }
    }

    for (int h = 0; h < 2; h++) {
        const uint32_t m = R32(actor + kHand[h]);
        const int kind = dw3::CostumeWeaponSlot(m);
        if (!kind) continue;
        const int want = kType[kind];
        if (g_seen.insert(uint64_t(kind) << 40 | uint64_t(uint16_t(nodes)) << 24 | uint64_t(uint8_t(slot)) << 8 | uint8_t(type)).second && g_logs < kMaxLogs)
            g_logs++, LOGI("weapon guard: %s weapon on actor %08X (unit %08X, officer %u): skeleton %d nodes, model slot %d (type %d)",
                           kWho[kind], actor, unit, G<uint8_t>(unit + 0x252), nodes, slot, type);
        if (type < 0 || type == want) continue;   // (not a model slot: nothing to go by)
        Taken& t = g_taken[actor];
        t.unit = unit, t.hand[h] = m;
        W32(actor + kHand[h], 0);
        if (g_logs < kMaxLogs)
            g_logs++, LOGI("weapon guard: actor %08X (unit %08X) is drawn as officer type %d (model slot %d), not %d: %s weapon taken from its %s hand",
                           actor, unit, type, slot, want, kWho[kind], h ? "left" : "right");
    }
}
