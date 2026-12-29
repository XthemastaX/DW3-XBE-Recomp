// Battle scenes' last lines: a scene (0x62C90 / 0x63030) ends when its paragraphs run out (0x6304A or 0x632B6: state
// 0x3C08D2 = 2, flag 4 in 0x3C08C8), and every frame of its fade out its cleanup 0x5E950 stops the voice channel if a
// line is still playing (state 0x274818 = 1: 0x5EA1D calls 0x17370). A line longer than its paragraph's time is cut
// off: XL's He Fei, Dong Zhuo's side (XL 78), Lu Bu's answer to Lu Meng's taunt (clip 5044, 4.6 s). Event scenes that
// end from their script (Chi Bi 74: Yuan Shao's and Cao Cao's arrivals, clips 5171-5172 / 5177-5178) never pass the
// paragraphs' end. Here any scene not skipped lets its last line finish; a skipped one (0x62939, 0x635FA) stops it.
#include <cstdint>

#include "core/log.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"

namespace {
bool g_played_out = false;   // the scene ran out of paragraphs (for the log)
bool g_skipped = false;      // the scene was skipped
bool g_logged = false;
}  // namespace

// [[hook]] at 0x63495: a scene starting
void Dw3SceneStart(X86Context& ctx, uint8_t* base) {
    (void)ctx; (void)base;
    g_played_out = false;
    g_skipped = false;
    g_logged = false;
}

// [[hook]] at 0x63052 and 0x632C3: the scene's paragraphs ran out
void Dw3ScenePlayedOut(X86Context& ctx, uint8_t* base) {
    (void)ctx; (void)base;
    g_played_out = true;
}

// [[hook]] at 0x62939 and 0x635FA: the scene skipped
void Dw3SceneSkipped(X86Context& ctx, uint8_t* base) {
    (void)ctx; (void)base;
    g_played_out = false;
    g_skipped = true;
}

// [[hook]] at 0x5EA1D, the cleanup's stop of a playing line (on_true 0x5EA22: keep it playing)
bool Dw3SceneKeepLine(X86Context& ctx, uint8_t* base) {
    (void)ctx; (void)base;
    if (g_skipped) return false;
    if (!g_logged) {
        g_logged = true;
        LOGI("scene: ended (%s) with its last line (clip %u) still playing, the line finishes",
             g_played_out ? "paragraphs out" : "script end", ::kernel::R32(0x3C0564));
    }
    return true;
}

namespace dw3 {
bool XlXtreme();   // src/game/xl_mode.cpp: XL content on and XTREME (XL's stages)
void SceneStartWhenLoaded();   // src/game/lang_german.cpp
}
// [[hook]] at 0x601BB, a scene's next paragraph taking over (0x60190 on: its text set) while a line still plays, about
// to stop it (on_true 0x601C0: as after the stop). On XL's stages the line plays on: XL's lines can run longer than
// their paragraph (11-10: Chi Bi, Zhang Jiao's side, Yuan Shao's arrival cut after "Heaven's judgement"). A new line
// still takes the channel over (0x5FF44), so lines never overlap
bool Dw3SceneParagraphKeepLine(X86Context& ctx, uint8_t* base) {
    (void)ctx; (void)base;
    if (!dw3::XlXtreme()) return false;
    // a line still loading (voice state 0x274818 = 1) would load and never play: 0x601BB skips the paragraph's start
    // (0x601D3). It starts once loaded (dw3_559-562: the Mountain Bandit defeat's "You are the last to die!", clip
    // 2872, asked 0.5 s before its paragraph, stayed silent)
    const bool loading = ::kernel::R32(0x274818) == 1;
    if (loading) dw3::SceneStartWhenLoaded();
    static int logged = 0;
    if (logged++ < 8)
        LOGI("scene: next paragraph while clip %u %s", ::kernel::R32(0x2184F4),
             loading ? "loads: it starts once loaded" : "plays: the line finishes");
    return true;
}
