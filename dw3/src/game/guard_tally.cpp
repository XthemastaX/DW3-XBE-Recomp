// Players 3 and 4's defeats count for players 1 and 2 (X, 29 Dec 2026), Free and Musou Mode only: Versus and the
// challenges have scores of their own.
//
// The game counts a player's own blows alone (0xD6740 and 0x12440, from 0xDA692); a bodyguard's go nowhere but into the squad's
// number. 3 is player 1's bodyguard, 4 player 2's, and what they beat with a screen of their own goes to that player as well:
// - an officer beaten joins his "worthy opponents" (player info + 0x10: 20 different ones at most, 0xD6799), which characters to
//   unlock are looked up in too (0x354D0), and gives him the officer's points (+ 0x38, 0x12440). One beaten while somebody
//   steers is credited to him outright (squad + 0x45, as 0xD6776 does), which 0xD6829 gives 100 more for.
// - the K.O.s stay apart as long as the battle runs: everyone's own number is on the screen, on the pause page and in an interim
//   save (four_views.cpp). They are added at its end, before 0x43030 makes merit of them (K.O.s squared / 200) and before the
//   results and the 1000 K.O.s (0x3577F) look at them. The next battle starts them at 0 (0x86A20).
#include <algorithm>
#include <cstdint>

#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
bool& GuardPlayers();               // guard_players.cpp
bool GuardSteered(uint32_t unit);
int FourViewsGuard(uint32_t unit);  // four_views.cpp: whose bodyguard with a screen it is, -1 nobody's
uint32_t FourViewsKos(uint32_t p);
}

namespace {
using ::kernel::G;
using ::kernel::R32;
using ::kernel::W32;

constexpr uint32_t kMode = 0x411928, kMusou = 4, kFree = 7;
constexpr uint32_t kFlags = 0x3E4BC4, kLeft = 0x100;   // the battle was left, no results
constexpr uint32_t kSlots = 0x4117B8, kSlotSize = 0x78, kWorthy = 0x10, kWorthies = 20, kKos = 0x24, kActive = 0x64;
constexpr uint32_t kLeaders = 0x3743C8, kSquadRows = 0x3986F8, kSquadSize = 0x48, kPlayer = 0x48;
constexpr uint32_t kMost = 9999;

bool Counts() {
    const uint16_t mode = G<uint16_t>(kMode);
    return dw3::GuardPlayers() && (mode == kFree || mode == kMusou);
}
uint32_t Slot(uint32_t p) { return kSlots + p * kSlotSize; }
}  // namespace

// [[hook]] at 0xDA6B9, a unit (edi, of squad ebx) beaten by one that is no player (esi)
void Dw3GuardTally(X86Context& ctx, uint8_t* base) {
    (void)base;
    const int p = Counts() ? dw3::FourViewsGuard(ctx.esi) : -1;
    if (p < 0 || !G<uint8_t>(Slot(p) + kActive)) return;
    const uint8_t kind = G<uint8_t>(ctx.edi + 0x242), officer = G<uint8_t>(ctx.edi + 0x251);
    if (!G<uint8_t>(ctx.edi + 0x243)) {   // a squad's leader
        if (dw3::GuardSteered(ctx.esi)) G<uint8_t>(ctx.ebx + 0x45) = uint8_t(p);
        if (const uint32_t leader = R32(R32(kLeaders) + (kPlayer + p) * 0x30)) {   // the player, for his squad
            const uint32_t squad =
                kSquadRows + (G<uint8_t>(leader + 0x244) * 0xFF + G<uint8_t>(leader + 0x249)) * kSquadSize;
            const X86Context saved = ctx;
            ::kernel::CallGuest(ctx, 0x12440, {ctx.ebx, squad, 0});
            ctx = saved;
        }
    }
    if (kind > 5 || kind == 1) return;   // no officer
    for (uint32_t i = 0; i < kWorthies; i++) {
        uint8_t& worthy = G<uint8_t>(Slot(p) + kWorthy + i);
        if (worthy == officer) return;
        if (worthy != 0xFF) continue;
        worthy = officer;
        LOGI("guard tally: player %d beat officer %u, a worthy opponent of player %d", p + 3, officer, p + 1);
        return;
    }
}

// [[hook]] at 0x43030, the battle's end about to make merit of the K.O.s (once a battle, 0x71B14)
void Dw3GuardTallyEnd(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    if (!Counts() || (R32(kFlags) & kLeft)) return;
    for (uint32_t p = 0; p < 2; p++) {
        const uint32_t theirs = dw3::FourViewsKos(p), at = Slot(p) + kKos, own = R32(at);
        if (!theirs || !G<uint8_t>(Slot(p) + kActive)) continue;
        W32(at, std::min(own + theirs, kMost));
        LOGI("guard tally: player %u's K.O.s %u and player %u's %u: %u", p + 1, own, p + 3, theirs, R32(at));
    }
}
