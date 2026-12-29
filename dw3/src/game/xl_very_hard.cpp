// XL's Very Hard (research: notes/xl_novice.md section 2a, "Very Hard port"). XL's Very Hard is harder than the Xbox's;
// each rule here runs only when dw3::XlVeryHardRules() says this battle plays XL's Very Hard (in-game difficulty
// 0x41192C == 3 and the F1 "Very Hard" setting, src/game/xl_novice.cpp). Otherwise the Xbox's code runs untouched.
//
// - officers' attack / defence permille on Very Hard: kinds 1-4 1800 / 1600 / 1650 / 1600 (Xbox 1650 / 1420 / 1370 /
//   1320), and written only if higher than the officer's own (XL 0x175460, Xbox 0xC67A0)
// - enemy units' Very Hard bonus +200 (Xbox +120; XL 0x159658, Xbox 0x86E2C)
// - after the enemy officers' growth at battle start, they re-run 0xC67A0 one kind higher (XL 0x10F838, Xbox 0x42009)
// - enemy named officers get their weapon's attack bonus (XL 0x194A50 .., Xbox 0xE77B9)
// - enemy named officers carry their 4th weapon: its element, built-in items and attack (XL 0x1BD5CC, Xbox 0x12ECC)
// XL unit fields are the Xbox's - 0x10 (XL +0x234 side = Xbox +0x244, +0x241 character = +0x251, +0x247 weapon = +0x257).
#include <cstdint>

#include "core/log.h"
#include "kernel/kernel.h"

namespace dw3 {
bool XlVeryHardRules();
}

namespace {
using ::kernel::G;
using ::kernel::R32;

constexpr uint32_t kMode = 0x411928;            // mode word (XL 0x334AF4): 9 / 10 = VS / Challenge
constexpr uint32_t kPlayer = 0x411808;          // the player unit the officers' stats come from
constexpr uint32_t kEnemyOfficers = 0x39CEB0;   // side 1 of the officer list 0x3986F8 (XL 0x2F6D28), 255 x 0x48
constexpr uint32_t kOfficerStats = 0xC67A0;     // (officer, kind): attack / defence from the player's (XL 0x175460)

bool VsOrChallenge() {
    int16_t m = G<int16_t>(kMode);
    return m == 9 || m == 10;
}
}  // namespace

// [[hook]] at 0xC68A9, 0xC67A0 after picking the permille (esi; edi = kind, ecx = the officer entry): on XL's Very
// Hard, kinds 1-4 use 1800 / 1600 / 1650 / 1600 and +0xE / +0xF are written only if higher than the officer's own
// (XL 0x1754F4 .. 0x1756C0). on_true 0xC690E (after the two writes)
bool Dw3XlVeryHardOfficerStats(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::XlVeryHardRules()) return false;
    static const uint32_t kPermille[5] = {0, 1800, 1600, 1650, 1600};
    if (ctx.edi >= 1 && ctx.edi <= 4) ctx.esi = kPermille[ctx.edi];
    uint32_t player = R32(kPlayer), officer = R32(ctx.ecx);
    uint32_t atk = G<uint8_t>(player + 0x25B) * ctx.esi / 1000, def = G<uint8_t>(player + 0x25A) * ctx.esi / 1000;
    if (atk > 0xFA) atk = 0xFA;
    if (def > 0xFA) def = 0xFA;
    if (G<uint8_t>(officer + 0xE) < atk) G<uint8_t>(officer + 0xE) = uint8_t(atk);
    if (G<uint8_t>(officer + 0xF) < def) G<uint8_t>(officer + 0xF) = uint8_t(def);
    return true;
}

// [[hook]] at 0x86E2C, unit setup, enemy side on Very Hard (add esi, 0x78): XL adds 200 (XL 0x159658)
void Dw3XlVeryHardUnit(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::XlVeryHardRules()) ctx.esi += 200 - 0x78;
}

// [[hook]] at 0x42009, battle start after the officers' growth loop (XL 0x10F830): on XL's Very Hard, not VS /
// Challenge, the enemy officers re-run 0xC67A0 one kind higher: kind 5 as 4, kinds 2-4 as 3 (XL 0x10F838 .. 0x10F8D4)
void Dw3XlVeryHardOfficerBoost(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::XlVeryHardRules() || VsOrChallenge()) return;
    int n = 0;
    for (uint32_t i = 0; i < 255; i++) {
        uint32_t entry = kEnemyOfficers + i * 0x48, officer = R32(entry);
        if (!officer) continue;
        uint8_t kind = G<uint8_t>(officer + 0x12);
        if (kind < 2 || kind > 5) continue;
        ::kernel::CallGuest(ctx, kOfficerStats, {entry, kind == 5 ? 4u : 3u});
        n++;
    }
    LOGI("very hard: %d enemy officers' stats raised", n);
}

// [[hook]] at 0xE77B9, 0xE7780 (weapon record eax applied to unit ecx), before the weapon's attack bonus +0x33 ->
// +0x25A that the Xbox gives players only (kind +0x242 == 0, not VS): on XL's Very Hard, not VS / Challenge, enemy
// (+0x244 == 1) named officers (+0x252 < 41) get it too (XL 0x194A3C .. 0x194A80, the same at 0x194BDC 0x194D5C
// 0x194E58 0x194FEC). on_true 0xE77CD (the bonus)
bool Dw3XlVeryHardWeaponBonus(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::XlVeryHardRules() || VsOrChallenge()) return false;
    uint32_t unit = ctx.ecx;
    if (G<uint8_t>(unit + 0x242) == 0) return false;   // a player: the Xbox's own path gives it
    return G<uint8_t>(unit + 0x244) == 1 && G<uint8_t>(unit + 0x252) < 41;
}

// [[hook]] at 0x12ECC, an officer unit's setup before its weapon is picked (jmp 0x13002: add esp, 8; call 0x11AB0):
// on XL's Very Hard, not VS / Challenge, enemy (+0x244 == 1) named officers (character +0x251 < 41) carry their 4th
// weapon, id 0x59 + character, instead (XL 0x1BD5BC .. 0x1BD608). on_true 0x1300C (after the call)
// What it gives them: 0x13651 applies +0x257 through 0xE7830 -> 0xE77F0 (XL 0x1BEA1C -> 0x194970), the 4th weapon's
// preset 0x268C00 + 16 * character (the same data as XL's 0x28A5C0): its 5 built-in items (0xE7610), its element bit
// (+0xC: 0x08000000 / 0x10000000 / 0x20000000 into +0x280, read by the hit code at 0x8B3CC; XL bits 42 / 43 / 44)
// and its 3rd weapon's ability bits and attack (+0x33, given to enemies by Dw3XlVeryHardWeaponBonus above)
bool Dw3XlVeryHardFourthWeapon(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::XlVeryHardRules() || VsOrChallenge()) return false;
    uint32_t unit = ctx.esi;
    uint8_t chr = G<uint8_t>(unit + 0x251);
    if (G<uint8_t>(unit + 0x244) != 1 || chr >= 41) return false;
    G<uint8_t>(unit + 0x257) = uint8_t(0x59 + chr);
    ctx.esp += 8;   // 0x13004's add esp, 8 (0x11980's arguments)
    ctx.eax = unit;
    return true;
}

// ---- XL's caps on a unit's built-in item bonuses (user 2026-11-13: XL's Very Hard enemies with half a morale bar of
// life and paper defence) ----
// The Xbox's item applier 0xE7610 (a unit's weapon / item presets, 0xE7830) adds each item's level with no cap: the
// life fields as words, the stats as bytes, so a Very Hard enemy officer (attack / defence near 250, his 4th weapon's
// items: Lu Bu's +30 attack, +60 defence, +90 life) wrapped his stats past 255 to almost nothing and went past 400
// life. XL's own applier (0x1950B0) adds in a register and caps: life +0x220 / +0x252 (Xbox +0x230 / +0x262) at 400,
// the stat bytes +0x24A.. (Xbox +0x25A..+0x25F) at 250. With XL content on, the adds go XL's way. [[hook]]s at each
// add (eax = the unit, ecx = the item's (code, level) pair); on_true "ret" (the applier returns after its one add).
namespace dw3 {
bool& XlMode();
}
namespace {
bool CapAdd(X86Context& ctx, uint32_t off, bool word) {
    if (!dw3::XlMode()) return false;
    uint32_t level = G<uint8_t>(ctx.ecx + 1);
    if (word) {
        uint32_t v = uint32_t(G<uint16_t>(ctx.eax + off)) + level;
        G<uint16_t>(ctx.eax + off) = uint16_t(v > 400 ? 400 : v);
    } else {
        uint32_t v = uint32_t(G<uint8_t>(ctx.eax + off)) + level;
        G<uint8_t>(ctx.eax + off) = uint8_t(v > 250 ? 250 : v);
    }
    return true;
}
}  // namespace
bool Dw3XlItemCapLifeBar(X86Context& ctx, uint8_t*) { return CapAdd(ctx, 0x262, true); }   // 0xE76A7
bool Dw3XlItemCapLife(X86Context& ctx, uint8_t*) { return CapAdd(ctx, 0x230, true); }      // 0xE76B9
bool Dw3XlItemCap25A(X86Context& ctx, uint8_t*) { return CapAdd(ctx, 0x25A, false); }      // 0xE76CB attack
bool Dw3XlItemCap25B(X86Context& ctx, uint8_t*) { return CapAdd(ctx, 0x25B, false); }      // 0xE76DA defence
bool Dw3XlItemCap25C(X86Context& ctx, uint8_t*) { return CapAdd(ctx, 0x25C, false); }      // 0xE76E9
bool Dw3XlItemCap25D(X86Context& ctx, uint8_t*) { return CapAdd(ctx, 0x25D, false); }      // 0xE76F7
bool Dw3XlItemCap25E(X86Context& ctx, uint8_t*) { return CapAdd(ctx, 0x25E, false); }      // 0xE7706
bool Dw3XlItemCap25F(X86Context& ctx, uint8_t*) { return CapAdd(ctx, 0x25F, false); }      // 0xE7715
