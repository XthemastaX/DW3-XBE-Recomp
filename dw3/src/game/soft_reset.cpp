// Soft reset, as the PS2 versions' Select + Start (the Xbox port has none, nor the Xbox LT + RT + Back + Start): Back +
// Start held half a second (settings_ui.cpp watches the pads).
//
// In a battle it does what the pause menu's Quit does, after the game's own fade out. The battle loop keeps its state in
// 0x3E4BC4 (0 playing, 1 / 2 player 1 / 2 paused, 0x100 leave the battle; 0x80 and 0x100 end its loop) and takes bits
// to set from 0x3E4BB8 at the end of each frame. A 1 or 2 opens the pause menu (0x70420); its menu (0x30E10) answering
// 1 or 3 is Quit, which sets 0x100 and leaves the battle with the result byte (0x411927) at 0: nothing won or lost, and
// back to the main menu. The fade is the one the menus and the attract demo use: 0x66BA0(frames, 0, 1) starts it,
// 0x66B90() is non-zero when it is done. Outside a battle the game restarts instead (the quick reboot Xbox titles use
// to relaunch; the window stays up).
//
// Start or Back, half the combo, would pause the battle first, and the pause menu runs a loop of its own. So in a battle
// a pause waits 0.1 s and is dropped when the combo forms: the battle's pause checks (0x7128E, 0x712A7) and its pause
// requests (bits 1 and 2 asked through 0x3E4BB8, as 0x707B0 does) are held at the merge into the state (0x71636).
// When the menu is open already (paused well before the combo), it is closed and its answer is Quit.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>

#include "app/app.h"
#include "core/input.h"
#include "common/settings_ui.h"
#include "game/code_mods.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"

namespace dw3 {
void GuardPlayersForget();     // src/game/guard_players.cpp
void FourViewsForget();        // src/game/four_views.cpp
bool FourMessageDrawn();       // ... three or four screens have the message in a box of their own
void GuardLevelForget();       // src/game/guard_level.cpp

namespace {

constexpr uint32_t kBattleState = 0x3E4BC4, kBattleSet = 0x3E4BB8;
constexpr uint32_t kPaused = 0x3, kLeaveBattle = 0x100, kBattleEnding = 0x180;
constexpr uint32_t kFadeStart = 0x66BA0, kFadeDone = 0x66B90;
constexpr uint32_t kFadeFrames = 30;
constexpr int64_t kPauseWaitMs = 100;

std::atomic<bool> g_requested{false};
std::atomic<bool> g_in_battle{false};  // from the battle's first view (taller_view.cpp) to its loop's exit (0x7167E)
std::atomic<bool> g_fading{false};
uint32_t g_frames = 0;
std::atomic<uint32_t> g_combo{0};  // controllers holding Back + Start now, a bit each
// a pause press waiting: the state bits it sets, since when
std::atomic<uint32_t> g_pause_bits{0};
std::atomic<int64_t> g_pause_since{0};
std::atomic<uint32_t> g_pause_release{0};  // let through: the merge passes these bits once
// the pause menu open when the reset comes: controller 1 gets a short release and a press of Start to close it (polls
// left, the last kPressPolls pressed), and its answer becomes Quit
constexpr int kReleasePolls = 6, kPressPolls = 6;
std::atomic<int> g_resume{0};
std::atomic<bool> g_quit_pause{false};
// from the reset until the battle is over and every button is let go, the game sees idle controllers (but for the
// close above): held buttons neither reach the game nor start a second reset
std::atomic<bool> g_block{false};
std::atomic<int64_t> g_block_since{0};
constexpr int64_t kBlockMaxMs = 15000;  // a safety net: never longer

int64_t NowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

bool AnyPressed(const input::Pad& pad) {
    if (pad.buttons) return true;
    for (uint8_t a : pad.analog)
        if (a > 30) return true;
    return false;
}

// the battle's pause check said pressed: it waits, unless the reset is under way
bool HoldPause(uint32_t bits) {
    if (!SoftReset()) return false;
    if (g_block || g_combo) return true;  // dropped
    if (!g_pause_bits.fetch_or(bits)) g_pause_since = NowMs();
    return true;
}

}  // namespace

void SoftResetRequest() {
    g_block_since = NowMs();
    g_block = true;
    g_requested = true;
}
void SoftResetInBattle() { g_in_battle = true; }
bool InBattle() { return g_in_battle; }   // a battle is under way

// outside a battle's loop, or its pause screen up: keyboard play's menu keys (GameInfo::in_menu)
bool InMenu() { return !g_in_battle || (::kernel::R32(kBattleState) & kPaused); }

void SoftResetCombo(int port, bool down) {
    uint32_t bit = 1u << (port & 3);
    if (down) g_combo |= bit;
    else g_combo &= ~bit;
}

// each pad poll (settings_ui.cpp), before anything else looks at it: true while the reset holds the controllers
bool SoftResetPad(int port, input::Pad& pad) {
    if (!g_block) return false;
    bool held = AnyPressed(pad);
    pad = input::Pad{.connected = pad.connected};
    int n = g_resume.load();
    if (port == 0 && n > 0) {
        if (n <= kPressPolls) pad.buttons = 0x10;  // Start pressed after a release
        g_resume = n - 1;
    }
    bool settled = !g_requested && !g_fading && !g_in_battle && g_resume.load() <= 0;
    if ((settled && !held && port == 0) || NowMs() - g_block_since > kBlockMaxMs) {
        g_block = false;
        LOGI("soft reset: controllers back");
    }
    return true;
}

// each frame, at the Swap. In a battle includes its pause screen (it draws no battle view), so it is tracked from the
// battle's views to its loop's exit, not by this frame's drawing.
void SoftResetFrame(X86Context& ctx) {
    // a waiting pause press: dropped by the combo, else let through
    if (uint32_t bits = g_pause_bits.load()) {
        if (g_combo || g_block || !g_in_battle) {
            g_pause_bits = 0;
        } else if (NowMs() - g_pause_since >= kPauseWaitMs) {
            g_pause_bits = 0;
            g_pause_release |= bits;
            ::kernel::W32(kBattleSet, ::kernel::R32(kBattleSet) | bits);
        }
    }
    if (g_fading) {
        // the fade done (or taking too long): leave the battle as Quit does
        if (::kernel::CallGuest(ctx, kFadeDone, {}) || ++g_frames > kFadeFrames * 3) {
            ::kernel::W32(kBattleSet, ::kernel::R32(kBattleSet) | kLeaveBattle);
            g_fading = false;
            bool paused = ::kernel::R32(kBattleState) & kPaused;
            if (paused) {
                g_quit_pause = true;
                g_resume = kReleasePolls + kPressPolls;
            }
            LOGI("soft reset: leaving the battle%s", paused ? " (closing the pause menu as Quit)" : "");
        }
        return;
    }
    if (!g_requested.exchange(false)) return;
    if (g_in_battle && !(::kernel::R32(kBattleState) & kBattleEnding)) {
        LOGI("soft reset: fading out of the battle");
        ::kernel::CallGuest(ctx, kFadeStart, {kFadeFrames, 0, 1});
        g_fading = true;
        g_frames = 0;
        return;
    }
    g_block = false;
    LOGI("soft reset: restarting the game");
    ::kernel::Relaunch(app::kGame.images.front().second);
}

}  // namespace dw3

// [[hook]] at 0x7167E, the battle loop's only way out (state bit 0x80 or 0x100): the battle is over
void Dw3BattleLeave(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    dw3::g_in_battle = false;
    dw3::g_quit_pause = false;
    dw3::g_pause_bits = 0;
    dw3::GuardPlayersForget();
    dw3::FourViewsForget();
    dw3::GuardLevelForget();
    dw3::CodeModsBattleEnd();
}

// [[hook]] at 0x7128E and 0x712A7, the battle's pause checks for player 1 and player 2 (eax non-zero: pressed): the
// press waits (SoftResetFrame lets it through, or the combo drops it)
void Dw3PauseCheck1(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.eax && dw3::HoldPause(1)) ctx.eax = 0;
}
void Dw3PauseCheck2(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (ctx.eax && dw3::HoldPause(2)) ctx.eax = 0;
}

// [[hook]] at 0x704F0, where the pause menu (0x70420) takes its menu's answer (eax; 1 or 3 Quit): closed by the reset,
// the answer is Quit, so the pause menu sets the leave bit itself and the battle goes back to the main menu
void Dw3PauseMenuChoice(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!dw3::g_quit_pause.exchange(false)) return;
    ctx.eax = 1;
    LOGI("soft reset: the pause menu closes as Quit");
}

// [[hook]] at 0x71636, where the battle merges the bits asked this frame (0x3E4BB8) into its state: a new pause request
// waits as the pause checks' presses do
void Dw3BattleMerge(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    dw3::CodeModsBattleFrame();
    uint32_t set = ::kernel::R32(dw3::kBattleSet);
    uint32_t pause = set & dw3::kPaused;
    if (!pause) return;
    uint32_t released = dw3::g_pause_release.exchange(0);
    uint32_t held = pause & ~released;
    if (held && (::kernel::R32(dw3::kBattleState) & dw3::kPaused) == 0 && dw3::HoldPause(held))
        ::kernel::W32(dw3::kBattleSet, set & ~held);
}

// [[hook]] at 0xC7EC0, the battle's message window drawn (on_true "ret"): skipped where three or four screens have drawn it
// their own way
bool Dw3SkipMessages(X86Context& ctx, uint8_t* base) {
    (void)ctx;
    (void)base;
    return dw3::FourMessageDrawn();
}
