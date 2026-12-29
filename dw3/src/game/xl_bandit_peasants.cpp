// The Mountain Bandit Campaign, Zhang Jiao's side (XL 95, XTREME): when the battle is lost to the Peasants' deaths.
// XL's events (XL 2787 / 2788, copied unchanged into slot 43):
//   events 2-6: Peasant leader 1 / 2 / 3 / 4 / 5 defeated (condition 2) -> action 22 (1, 1): set event 1's fired flag
//               (event 1's own conditions, 14 side 0 has a player / has none, never hold: this is its only way in)
//   event 0:    event 1 fired and event 18 (all escaped) not -> 31 3, 4 2 (the defeat)
// (events 5 and 6 test each other's flag, so only one of Peasants 4 and 5 sets anything.)
// The Xbox's action 22 (0xC5440) just sets the flag, so the first leader down loses the battle. XL's PS2 program
// (SLUS_206.17 0x226C60, action table 0x28EE40 entry 22) has its own case for stage 95 (byte 0x33490C): it writes
// event 1 only once 3 of events 2-6 have fired. In the PS2 game the battle is lost when all five Peasant leaders are
// down (the user's PS2 XL video, 20 Dec; also the Conditions page, "or all civilians are eliminated"), so the port
// loses it then: action 22's write of event 1 waits while a leader stands, and the event runner (0xC6E60) sets event
// 1 itself once all five are down and the battle is still on (Peasant 5's death may set nothing, events 5 / 6).
// Plain guest memory: back-portable.
#include <cstdint>
#include <unordered_map>

#include "core/log.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"
namespace dw3 {
bool XlXtreme();   // src/game/xl_mode.cpp
}  // namespace dw3
uint32_t XlSlotOf(uint32_t slot);   // src/game/xl_conditions.cpp
int XlVariantSlot();                // src/game/xl_variant.cpp

namespace {
constexpr uint32_t kSlot = 0x4117A4, kStage = 95, kFired = 0x587720;
constexpr uint32_t kUnits = 0x3986F8, kSide = 0x47B8, kEntry = 0x48, kDefeated = 0x40250;
constexpr uint32_t kLossEvent = 1, kOtherEnd = 18, kFirst = 1, kLast = 5;

bool OnBandit() {
    if (!dw3::XlXtreme() || XlVariantSlot() >= 0) return false;
    return XlSlotOf(::kernel::G<uint8_t>(kSlot)) == kStage;
}

// how many of the five Peasant leaders (side 0 units 1-5) are down (condition 2's test)
uint32_t LeadersDown(X86Context& ctx) {
    uint32_t n = 0;
    for (uint32_t u = kFirst; u <= kLast; u++)
        if (::kernel::CallGuest(ctx, kDefeated, {kUnits + 0 * kSide + u * kEntry})) n++;
    return n;
}
}  // namespace

// [[hook]] at 0xC5440, action 22 (set an event's fired flag; [esp + 4] = its parameters: +0 value, +4 event;
// on_true "ret", eax 0 as the handler's own return): on XL 95 event 1 waits while a Peasant leader stands
bool Dw3XlBanditPeasantHold(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t p = ::kernel::R32(ctx.esp + 4);
    if (::kernel::R32(p + 4) != kLossEvent || !::kernel::R32(p) || !OnBandit()) return false;
    uint32_t down = LeadersDown(ctx);
    if (down > kLast - kFirst) return false;
    LOGI("bandit peasants: a Peasant leader is down (%u of 5); the battle goes on", down);
    ctx.eax = 0;
    return true;
}

// [[hook]] at 0xC6E60, the event runner: on XL 95, all five leaders down and the battle still on -> event 1
void Dw3XlBanditPeasantCheck(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (::kernel::G<uint8_t>(kFired + kLossEvent) || ::kernel::G<uint8_t>(kFired + kOtherEnd) || !OnBandit()) return;
    if (LeadersDown(ctx) <= kLast - kFirst) return;
    ::kernel::G<uint8_t>(kFired + kLossEvent) = 1;
    LOGI("bandit peasants: all five Peasant leaders are down: the battle is lost");
}

// ---- XL 95's defeat scene: the Peasant holds nothing (always, not the mod) ----
// Action 4 with 2 (event 0, the defeat) builds the end scene from the player's unit (0xC5EE0(5, unit) -> 0x63690).
// XL's scene script for slot 95 first draws that unit as the Peasant a bandit kills ("Help.. Help me!"), then as the
// player again. The Peasant part keeps the hands the unit already has (the drawn actor's +0x1240 / +0x1244, set by
// 0x45FE0 at +0xF0 + 0x1150 / 0x1154): dw3_558 / 560, the player's weapon (Engulfing Lightning with the Raiden
// costume). The switch back to the player sets them again through 0x45FE0 (dw3_562: at 204 s, after the Peasant's
// lines; blocking that call emptied the player's hands instead). So at the scene's start the unit's drawn actor's
// hands are emptied once (0: 0x45FE0's own "none") and the game's own switch back fills them.
// The drawn actor of a unit: noted from 0x45FE0 (src/game/xl_weapon_meshes.cpp's hook: actor = esi - 0xF0, its unit
// [actor + 0xB8]); the unit is the squad's model (squad +0x39 < 0x4A: [[0x3743C8] + 48 * squad]).
namespace {
// unit -> its drawn actor, every unit 0x45FE0 arms (soldiers too: dw3_564's 16-entry ring lost the player's)
std::unordered_map<uint32_t, uint32_t> g_drawn;
}

namespace dw3 {
void XlBanditNoteActor(uint32_t unit, uint32_t actor) {   // src/game/xl_weapon_meshes.cpp: 0x45FE0
    if (unit) g_drawn[unit] = actor;
}
}

// [[hook]] at 0xC5EE0, the battle's end scene (entry: [esp + 4] kind, [esp + 8] the unit's battle table entry)
void Dw3XlBanditEndScene(X86Context& ctx, uint8_t* base) {
    (void)base;
    uint32_t kind = ::kernel::R32(ctx.esp + 4), unit = ::kernel::R32(ctx.esp + 8);
    if (kind != 5 || !unit || !dw3::XlXtreme() || XlVariantSlot() >= 0 || XlSlotOf(::kernel::G<uint8_t>(kSlot)) != kStage)
        return;
    uint32_t squad = ::kernel::G<uint8_t>(unit + 0x39);
    if (squad >= 0x4A) return;
    uint32_t model = ::kernel::R32(::kernel::R32(0x3743C8) + 48 * squad);
    if (auto it = g_drawn.find(model); model && it != g_drawn.end() && it->second) {
        ::kernel::W32(it->second + 0x1240, 0);
        ::kernel::W32(it->second + 0x1244, 0);
        LOGI("bandit peasants: the defeat scene's Peasant (unit %08X, actor %08X) holds no weapon", model, it->second);
        return;
    }
    LOGW("bandit peasants: the defeat scene's unit %08X has no drawn actor noted; its hands stay", model);
}
