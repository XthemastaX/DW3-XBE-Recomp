// XL's special Chi Bi (XL content on): Free Mode, XL 73 (Chi Bi, Dong Zhuo's side; XTREME's slot 17 here), started
// with L2 + R2 held while confirming the side once Lu Bu's Tactics costume is unlocked. Lu Bu is then the enemy in his
// Dynasty Tactics outfit, his army's soldiers and generic officers wear white / silver, and Cham-ba-ra plays. Research
// and hooks: notes\xl_special_chibi.md, notes\xl_special_chibi_hooks.toml.
//
// XL (SLUS_206.17):
// - the Free Mode stage select's side confirm (0x1E1A74, Cross): pad word gp-0x7830 & 0x100 and & 0x200 (L2, R2
//   held) -> gp-0x724C = 1, else 0 (0x1E1ADC-0x1E1AEC); at the select's end it is cleared again (0x1E1CA8-0x1E1CE8)
//   unless Lu Bu's Tactics flag [0x29CCF8] is set, the menu mode gp-0x7DE8 is 0x11 (Free Mode), the map gp-0x7240 is
//   8 (Chi Bi) and the side gp-0x7244 is 1 (Dong Zhuo's). No difficulty or Musou course test: the flag needs the
//   costume, and the costume needs the first win over the Tactics Lu Bu (Very Hard, the seven courses cleared;
//   src/game/xl_costume_select.cpp's XlTacticsLuBuEnemy), so the special start is that battle's rematch.
// - the character select's list (0x1E5AF4-0x1E5B1C): with the flag and the costume, Lu Bu is left out.
// - Free Mode's runner (0x144E70), after the battle's set-up 0x10E820 (0x1588E0 sets [0x334AF7]'s bits, bit value 4 =
//   the Tactics Lu Bu as the enemy, the normal path): XL mode gp-0x79C4, gp-0x724C and slot 0x49 -> [0x334AF7] |= 4
//   (0x144EE8-0x144F24). Then for either path, bit 4 set -> the battle's music override [0x3651EC] = 0x25, XL's track
//   37 Cham-ba-ra (0x144F28-0x144F44; 0x26 = none, reset by 0x176B90). The battle start plays the override when it is
//   not 0x26 (0x145F6C), and the event action "play music" (0x2265E0) does nothing while it is 0x25.
// - every unit's set-up (0x1BCE40's tail, 0x1BEAD0-0x1BEBE4): bit 4, the unit's side +0x234 == 1 (the enemy) and slot
//   0x49 -> its model +0x242: 0x2D / 0x2F -> 0x29, 0x2E / 0x30 -> 0x2A, 0x31 / 0x33 -> 0x32 (jump table 0x2CB6F0);
//   then its uniform +0x243: 0x29 / 0x2A / 0x2C / 0x32 -> 15, 0x2B -> 5, 0x34-0x37 -> 7. Uniform 15 of the Male models
//   is one of XL's appended palettes (the white / silver one); the Xbox's files have 10 uniforms, XL's 18
//   (src/game/xl_soldier_tex.cpp serves XL's files and raises the counts at each battle start, xl\runan\soldier_tex.bin).
// - Lu Bu's model, texture, face (per type) come from the bit as in the normal path: already ported
//   (xl_costume_select.cpp, dw3::g_tactics_enemy).
//
// Here (the Xbox): the trigger state is read when the side screen's confirm is pressed (0xD04C4: 0x43AB0(0x110)), from
// the game's own pad objects (0x3A57CC + 0x144 * pad: XINPUT_GAMEPAD at + 4, its analog buttons at + 6, left / right
// trigger + 0xC / + 0xD; the game counts an analog button held past 0x1E, 0xEADE0). Players 1 and 2's pads (map
// 0x3A5CEC + 4 * player, 4 = none). The keyboard's menu keys hold the triggers with Q and E (the SDK's menu layout).
// The flag is decided once the pick is stored (0xD0606: map [0x594F68], side [0x595158], mode [0x594F10]).
#include <cstdint>

#include "common/settings_ui.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"

namespace dw3 {
bool XlXtreme();                 // src/game/xl_mode.cpp: XL content on and XTREME (XL's stages)
bool XlTacticsUnlocked(int k);   // src/game/xl_costume_select.cpp
extern bool g_tactics_enemy;     // src/game/xl_costume_select.cpp: this battle has the Tactics Lu Bu (XL bit value 4)
}
uint32_t XlSlotOf(uint32_t slot);   // src/game/xl_conditions.cpp: the running slot's XL stage

namespace {
using ::kernel::G;
using ::kernel::R16;
using ::kernel::R32;

constexpr uint32_t kSlot = 0x4117A4, kGameMode = 0x411928, kFree = 7, kXlChiBiDongZhuo = 0x49;
constexpr uint32_t kSelMode = 0x594F10, kSelMap = 0x594F68, kSelSide = 0x595158, kSelGone = 0x595180;
constexpr uint32_t kChiBi = 8, kDongZhuoSide = 1;
constexpr uint32_t kPadObjs = 0x3A57CC, kPadSize = 0x144, kPadHandle = 0xC8, kPadLt = 0xC, kPadRt = 0xD;
constexpr uint32_t kPlayerPad = 0x3A5CEC, kNoPad = 4;
constexpr uint8_t kHeld = 0x1E;
constexpr uint32_t kMusic = 0x58785C;            // the battle's music override (XL 0x3651EC); 0x25 none (0xC5DCC)
constexpr uint8_t kNoMusic = 0x25, kChambara = 38;   // track 38: XL's Cham-ba-ra here (src/game/xl_music.cpp)
constexpr uint32_t kModelTable = 0x21B138, kModelStride = 0x120, kUniforms = 0xA;
constexpr uint8_t kLuBu = 0xC;

bool g_confirmed = false;   // the side screen's confirm was pressed (the pick is stored at 0xD0606)
bool g_triggers = false;    // ... with both triggers held
bool g_special = false;     // XL gp-0x724C: the special start chosen (kept until the next pick, as XL)

bool TriggersHeld() {
    for (uint32_t p = 0; p < 2; p++) {
        uint32_t pad = R32(kPlayerPad + 4 * p);
        if (pad >= kNoPad) continue;
        uint32_t o = kPadObjs + kPadSize * pad;
        if (R32(o + kPadHandle) && G<uint8_t>(o + kPadLt) > kHeld && G<uint8_t>(o + kPadRt) > kHeld) return true;
    }
    return false;
}

// the running battle is XL 73 (Chi Bi, Dong Zhuo's side): XTREME's slot 17
bool ChiBi73() { return dw3::XlXtreme() && XlSlotOf(G<uint8_t>(kSlot)) == kXlChiBiDongZhuo; }

int Uniforms(uint8_t model) { return G<int16_t>(kModelTable + uint32_t(model) * kModelStride + kUniforms); }
}  // namespace

namespace dw3 {
bool XlSpecialChiBiArmed() { return g_special; }

// XL 0x144EE8-0x144F24: this Free Mode battle is the special Chi Bi (called at the battle's set-up, 0x6E410)
bool XlSpecialChiBi() {
    return g_special && XlMode() && R16(kGameMode) == kFree && ChiBi73();
}
}  // namespace dw3

// [[hook]] at 0xD04D8, the stage select's side screen: the confirm (0x110) pressed, its sound next (XL 0x1E1A74)
void Dw3XlSpecialChiBiConfirm(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    g_confirmed = true;
    g_triggers = TriggersHeld();
}

// [[hook]] at 0xD0606, the stage select over (a side picked: map and side stored at 0xD05FB / 0xD0601; or left):
// XL 0x1E1ADC-0x1E1AEC and 0x1E1CA8-0x1E1CE8
void Dw3XlSpecialChiBiPick(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    if (!g_confirmed) return;   // left without a pick: the flag stays as it was (XL)
    g_confirmed = false;
    if (R32(kSelGone)) return;
    bool held = g_triggers;
    bool was = g_special;
    g_special = held && dw3::XlMode() && dw3::XlXtreme() && R32(kSelMode) == kFree && R32(kSelMap) == kChiBi &&
                R32(kSelSide) == kDongZhuoSide && dw3::XlTacticsUnlocked(0);
    if (g_special)
        LOGI("xl special chi bi: chosen (%s%s)", g_triggers ? "LT + RT held" : "debug: forced",
             dw3::XlTacticsUnlocked(0) ? "" : ", debug: without Lu Bu's Tactics costume");
    else if (g_triggers && dw3::XlMode())
        LOGI("xl special chi bi: LT + RT held on map %u side %u (mode %u, %s, Lu Bu's Tactics costume %s): not special",
             R32(kSelMap), R32(kSelSide), R32(kSelMode), dw3::XlXtreme() ? "XTREME" : "ORIGINAL",
             dw3::XlTacticsUnlocked(0) ? "unlocked" : "locked");
    else if (was)
        LOGI("xl special chi bi: off (a side picked without LT + RT)");
}

// [[hook]] at 0x36DA5, the character list's builder, any mode but Musou (edi = the mode, esi = the character; on_true
// 0x36D49: left out): Free Mode leaves Lu Bu out after the special start (XL 0x1E5AF4)
bool Dw3XlSpecialChiBiList(X86Context& ctx, uint8_t* base) {
    (void)base;
    return ctx.edi == kFree && ctx.esi == kLuBu && g_special && dw3::XlMode();
}

// [[hook]] at 0x136EF, a unit's set-up done (esi = the unit; every unit, after 0xBB160): XL 0x1BEAD0, the enemy's
// soldiers in the battle with the Tactics Lu Bu
void Dw3XlSpecialChiBiUnit(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::g_tactics_enemy) return;
    uint32_t u = ctx.esi;
    if (!u || G<uint8_t>(u + 0x244) != 1 || !ChiBi73()) return;
    uint8_t& model = G<uint8_t>(u + 0x252);   // XL +0x242
    switch (model) {
        case 0x2D: case 0x2F: model = 0x29; break;
        case 0x2E: case 0x30: model = 0x2A; break;
        case 0x31: case 0x33: model = 0x32; break;
        default: break;
    }
    int colour;
    switch (model) {
        case 0x34: case 0x35: case 0x36: case 0x37: colour = 7; break;
        case 0x2B: colour = 5; break;
        case 0x29: case 0x2A: case 0x2C: case 0x32: colour = 15; break;
        default: return;
    }
    // XL's uniforms past the Xbox's (the counts xl_soldier_tex.cpp raised for this battle); without them the stage's
    // own uniform stays (no palette past the loaded texture's)
    if (colour >= Uniforms(model)) {
        static int logged = 0;
        if (logged++ < 4)
            LOGW("xl special chi bi: model %02X has %d uniforms, XL's %d not shown (soldier_tex.bin missing, or the "
                 "Lady Guards' Xbox look)", model, Uniforms(model), colour);
        return;
    }
    G<uint8_t>(u + 0x253) = uint8_t(colour);   // XL +0x243
}

// [[hook]] at 0x71A89, the battle start's music (the override [0x58785C] read next; 0x25 = the stage's track): the
// Tactics Lu Bu's battle plays Cham-ba-ra (XL 0x144F28-0x144F44, either path)
void Dw3XlSpecialChiBiMusic(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    uint8_t& music = G<uint8_t>(kMusic);
    if (dw3::g_tactics_enemy && dw3::XlMode()) {
        music = kChambara;
        LOGI("xl special chi bi: Cham-ba-ra (track 38) as the battle's music");
    } else if (music == kChambara) {
        music = kNoMusic;
    }
}

// [[hook]] at 0xC5740, the event action "play music" (cdecl, [esp + 4] = its data, returns 1; on_true "ret"): kept
// off while Cham-ba-ra is the override (XL 0x2265F0)
bool Dw3XlSpecialChiBiEventMusic(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (G<uint8_t>(kMusic) != kChambara) return false;
    ctx.eax = 1;
    return true;
}
