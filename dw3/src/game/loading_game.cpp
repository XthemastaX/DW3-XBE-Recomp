// The Now Loading screen's cut minigame (X, 24 Dec: "restore the rest of the cut loading screen minigame"), an option:
// mod_loading_game, off by default.
//
// What is left of it on every disc: each stage name picture (file 1259's 26, XL's too) carries, beside the moving band
// the screen uses, art no code draws: at (0, 48) a strip of eight 16 x 16 cells, 7 . . star . club . . , lying on its side; at (128, 48)
// three 16 x 16 windows; at (256, 0) four 64 x 16 words, "HIT (X)", "COOL !!", "GOOD !", "Booo...". A slot machine: a
// reel, three windows to see it through, the prompt to stop it and what came of it. The screen's code (0x842C0-0x84ACE,
// the same on the PS2) only kept the button: each press speeds the band up (0x84660). The rules, speeds and places
// here are the port's own; only the pictures are Koei's.
//
// - Three reels roll down from the start, the strip turned upright; the confirm button stops them left to right, each on its nearest cell. Three
//   equal pictures (not dots): COOL. Two: GOOD. Else Booo. The button again plays again.
// - The loading thread (0x848B0) runs the screen's frames and leaves when the loader says it is done ([0x40E0CC] = 1).
//   Loading takes under a tenth of a second on a PC, so it stays (the two tests of that, 0x8495F and 0x849C7) until
//   nothing was pressed for 3 seconds, or a round is over; Start or cancel leaves at once. The main thread waits for
//   the thread anyway (0x84840). "Now Loading" then gives way to the Start button and "Next" (X, as the Remaster's
//   loading screen: nobody should think the game needs the minigame to load). The attract demo and the disc error message play and wait for nothing.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "audio/audio.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
bool g_loading_game = false;
bool& LoadingGame() { return g_loading_game; }   // mod_loading_game
bool ButtonIconsPs();                            // src/game/button_icons.cpp: the setting, or what was pressed last
bool ButtonIconsKeys();
uint32_t ServedPack();                           // src/game/lang_german.cpp: 1 German, 2 French
}  // namespace dw3

namespace {
using ::kernel::CallGuest;
using ::kernel::CallGuest64;
using ::kernel::G;
using ::kernel::R32;

constexpr uint32_t kPacket = 0xC8B60, kSend = 0xE7390, kQuad = 0xC92C0, kSetup = 0xC8C40, kTex0 = 0x89FF0, kGlyph = 0x7F0C0;
constexpr uint32_t kPress = 0x43A50, kPads = 0x3A57C8, kSound = 0x19410;
constexpr uint32_t kBuffer = 0x5982A0, kFrames = 0x5982A8, kLists = 0x456BC0;
constexpr uint32_t kState = 0x40E0CC, kDiscError = 0x40E0D4, kFlags = 0x3E4BC4;   // state 1: loaded; flags 0x10: the demo
constexpr uint32_t kQuadSize = 0xD0, kZ = 0xFFFE;
constexpr uint32_t kA = 0x100, kStart = 0x10, kCancel = 0x220;
// the menus' sounds (ss.xwb): the cursor's tick; an error's low buzz; a choice's drum; the strike with a ringing chime of
// a main menu choice. A sound's buffer is only free again once 0x1A6C0 has seen it end; the menus and the battle call it
// every frame, this screen never did, and each sound was heard once (X)
constexpr uint32_t kStopSound = 1, kBooSound = 5, kGoodSound = 3, kCoolSound = 2, kSoundFrame = 0x1A6C0;
constexpr uint32_t kFontSetup = 0x80030, kText = 0x7F3F0;
// "Now Loading" in the screen's own list (0x84630): 20 letters in each of its two copies
constexpr uint32_t kScreen = 0x40B910, kScreenSize = 0x1310, kLoadingText = 0x2D0, kLetter = 0xD0;

// in frames (60 a second)
constexpr int kNoPress = 180, kThinking = 600, kResult = 100, kAgainAfter = 15;
// 16ths of a texel a frame: a picture passes in 13, 11 and 10 frames (32, 37, 43 at first: X's 56 rounds, 1 GOOD).
// A press is seen a few frames after the picture was: one that was at the window up to kLate frames ago counts
constexpr int kSpeed[3] = {20, 23, 26}, kSettle = 24, kLate = 3;
constexpr int kCell = 16 * 16, kReel = 8 * kCell;
enum Word { kHit, kCool, kGood, kBoo };

// the cross's ball (columns 31 to 50 of the words' block) with an A in place of its cross, drawn here for the Xbox
// controller; an index a pixel. It goes into the picture where Koei's is empty, beside the reels' windows
constexpr int kAU = 176, kAV = 48, kAW = 20;
constexpr const char* kA16[16] = {
    "00000035554200000000",
    "00003588665531000000",
    "00058885554564100000",
    "003B86439B9344310000",
    "01895534BBB533320000",
    "03D53438BBB833321000",
    "0683444BB9BB54321000",
    "0554337BA4AB73321000",
    "044333ABA9ABA3321000",
    "023336BB9AABB5321000",
    "012349B62446B9311000",
    "00134BA33344AB310000",
    "00113343333434210000",
    "00012133333211100000",
    "00001111111111000000",
    "00000010000100000000",};
constexpr uint32_t kLetterBlue = 0x8065322F;   // the letters' 94, 100, 201 over white, 0x80 the texture's own colour

// the packets, low as the draw chain needs them (as src/game/xl_bg_names.cpp)
constexpr uint32_t kBufSize = 0x2000;
uint32_t g_low = 0, g_str = 0;
bool g_words = false;   // the four words turned inside out (Dw3LoadingGamePicture)
bool g_tried = false;

// the battle is loaded: a jingle of the game's own, X's choice (sound 2 of st.xwb, stereo, 22050 Hz). Its bank may not be in
// memory on this screen, so it is read from the game's files and mixed in after the game's sounds, as loud as a menu's
constexpr const char* kChimeFile = "d:\\media\\sounds\\st.xwb";
constexpr uint32_t kChime = 2, kSoundVolume = 0x276DAC;   // how much quieter the game's sounds play, 100ths of a dB
constexpr float kChimeGain = 0.3f;
std::vector<float> g_chime;            // stereo at audio::kRate; not changed once Mix is set
std::atomic<uint32_t> g_chime_at{~0u}; // the frame to play next; past the end: silent
std::atomic<float> g_chime_gain{0};

void Mix(float* out, uint32_t frames) {   // (the output thread)
    const uint32_t n = uint32_t(g_chime.size() / 2);
    uint32_t at = g_chime_at.load();
    if (at >= n) return;
    const float gain = g_chime_gain.load();
    const uint32_t from = at;
    for (uint32_t i = 0; i < frames && at < n; i++, at++)
        for (uint32_t c = 0; c < 2; c++) out[i * 2 + c] += g_chime[at * 2 + c] * gain;
    uint32_t was = from;
    g_chime_at.compare_exchange_strong(was, at);   // (unless it was started again just now)
}

// Xbox ADPCM, two channels: blocks of 72 bytes, 64 frames. Each channel's first sample and step, then 4 bytes a channel in turn
std::vector<float> Decode(const uint8_t* p, size_t size) {
    static constexpr int kStep[89] = {
        7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118,
        130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060,
        1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484,
        7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
    static constexpr int kIndex[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
    std::vector<float> out(size / 72 * 128);
    for (size_t b = 0; b < size / 72; b++, p += 72)
        for (int c = 0; c < 2; c++) {
            int v = int16_t(p[4 * c] | p[4 * c + 1] << 8), at = std::min<int>(p[4 * c + 2], 88);
            for (int k = 0; k < 64; k++) {
                const int n = p[8 * (1 + k / 8) + 4 * c + k % 8 / 2] >> (k % 2 * 4) & 15, step = kStep[at];
                const int d = (step >> 3) + (n & 1 ? step >> 2 : 0) + (n & 2 ? step >> 1 : 0) + (n & 4 ? step : 0);
                v = std::clamp(n & 8 ? v - d : v + d, -32768, 32767), at = std::clamp(at + kIndex[n & 7], 0, 88);
                out[b * 128 + k * 2 + c] = float(v) / 32768.0f;
            }
        }
    return out;
}

void LoadChime() {
    static bool tried = false;
    if (tried) return;
    tried = true;
    std::vector<uint8_t> f;
    const auto rd = [&](size_t a) { uint32_t v = 0; if (a + 4 <= f.size()) std::memcpy(&v, &f[a], 4); return v; };
    // the bank: its count at 12, 20 bytes a sound from 80 (format, place, size), then the sounds
    if (!::kernel::ReadGameFile(kChimeFile, f) || f.size() < 80 || std::memcmp(f.data(), "WBND", 4) || rd(12) <= kChime) {
        LOGW("loading game: no sound for loaded (%s, %u bytes)", kChimeFile, uint32_t(f.size()));
        return;
    }
    const uint32_t e = 80 + 20 * kChime, format = rd(e), rate = format >> 4 & 0x7FFFFFF;
    const uint64_t from = 80 + 20 * uint64_t(rd(12)) + rd(e + 4), size = rd(e + 8);
    if ((format & 15) != 5 || !rate || from + size > f.size()) {   // ADPCM, two channels
        LOGW("loading game: the sound for loaded has another format (%08X)", format);
        return;
    }
    const std::vector<float> in = Decode(&f[from], size);
    const size_t n = in.size() / 2;
    if (n < 2) return;
    g_chime.resize(size_t(uint64_t(n - 1) * audio::kRate / rate) * 2);
    for (size_t i = 0; i < g_chime.size() / 2; i++) {
        const double at = double(i) * rate / audio::kRate;
        const size_t k = std::min(size_t(at), n - 2);
        const float t = float(at - double(k));
        for (size_t c = 0; c < 2; c++) g_chime[i * 2 + c] = in[k * 2 + c] * (1 - t) + in[k * 2 + 2 + c] * t;
    }
    audio::SetModMixer(Mix);
}

void Chime() {
    if (g_chime.empty()) return;
    g_chime_gain = kChimeGain * std::pow(10.0f, -float(std::min<uint32_t>(R32(kSoundVolume), 10000)) / 2000.0f);
    g_chime_at = 0;
    LOGI("loading game: loaded, the jingle at %.3f", g_chime_gain.load());
}

struct Game {
    int at[3] = {}, target[3] = {};   // the reels, in 16ths of a texel
    int stopped = 0;                  // reels stopped
    int idle = 0;                     // frames since the last press (or since loading was done)
    int result = -1;                  // the Word, once all three have settled
    int shown = 0;                    // frames of it
    int rounds = 0;
    bool pressed = false, leave = false, loaded = false;
} s;

bool On() { return dw3::g_loading_game && !(G<uint8_t>(kFlags) & 0x10) && R32(kDiscError) == 0; }

bool Ready() {
    if (g_tried) return g_low != 0;
    g_tried = true;
    uint32_t base = 0, size = 2 * kBufSize;
    const uint32_t st = mem::AllocateVirtual(base, size, mem::kMemReserve | mem::kMemCommit, 4 /* PAGE_READWRITE */);
    if (st != 0 || !base || base + 2 * kBufSize > 0x10000000u) {
        LOGW("loading game: no low memory (%08X at %08X), the screen stays as it is", st, base);
        return false;
    }
    g_low = base;
    g_str = mem::AllocSystem(32, 16);
    return true;
}

bool Press(X86Context& ctx, uint32_t id) {
    const uint32_t saved = ctx.ecx;
    ctx.ecx = kPads;
    const bool r = CallGuest(ctx, kPress, {id, 0}) != 0;
    ctx.ecx = saved;
    return r;
}
// the sounds' frame, and the menu bank's buffers free as soon as their sound has ended: there are only three
// (0x274840 + 0x2498, 0x18 bytes each: + 0x10 in use, + 0x14 frames since the end; the game waits for ten of those)
void SoundFrame(X86Context& ctx) {
    CallGuest(ctx, kSoundFrame, {});
    const uint32_t slots = R32(0x274840 + 0x2498);
    for (uint32_t i = 0; slots && i < 3; i++)
        if (R32(slots + i * 0x18 + 0x10) == 1 && R32(slots + i * 0x18 + 0x14) >= 2) G<uint32_t>(slots + i * 0x18 + 0x10) = 0;
}
// only once loading is done: the loader opens the sound banks while the screen is up
void Sound(X86Context& ctx, uint32_t n) {
    if (s.loaded) CallGuest(ctx, kSound, {n, 0x7F});
}

void Spin() {
    s.stopped = 0, s.result = -1, s.shown = 0, s.idle = 0;
    uint32_t r = R32(kFrames) * 2654435761u;
    for (int& at : s.at) at = int((r >> 13) % kReel), r = r * 1664525u + 1013904223u;
}

int PictureAt(int at) {   // 1 the 7, 2 the star, 3 the club, 0 a dot
    static constexpr int kPictures[8] = {1, 0, 0, 2, 0, 3, 0, 0};
    return kPictures[(at / kCell) & 7];
}
int Picture(int reel) { return PictureAt(s.target[reel]); }

// where a reel stopped now comes to rest: the picture at the window, or the one just gone by, or else it slides on to the
// next, as a real machine's do. Never a dot (X's 168 rounds with them: no COOL)
int Rest(int reel) {
    const auto cell = [&](int ago) { return (s.at[reel] + ago * kSpeed[reel] + kCell / 2) / kCell * kCell; };
    for (int ago = 0; ago <= kLate; ago++)
        if (PictureAt(cell(ago))) return cell(ago);   // (kReel: the first again, taken off once there)
    int at = cell(0);
    while (!PictureAt(at)) at -= kCell;   // (the first cell is a picture: never below 0)
    return at;
}

void Step(X86Context& ctx) {
    if (!s.loaded && R32(kState) == 1) s.loaded = true, s.idle = 0, Chime();
    if (s.loaded) SoundFrame(ctx);
    const bool a = Press(ctx, kA);
    if (s.loaded && (Press(ctx, kStart) || Press(ctx, kCancel))) s.leave = true;
    if (a && s.result >= 0 && s.shown >= kAgainAfter) {
        Spin();
        Sound(ctx, kStopSound);
    } else if (a && s.stopped < 3) {   // the next reel, to the nearest picture
        const int i = s.stopped++;
        s.target[i] = Rest(i);
        s.pressed = true, s.idle = 0;
        Sound(ctx, kStopSound);
    } else {
        s.idle++;
    }
    bool settled = s.stopped == 3;
    for (int i = 0; i < 3; i++) {
        if (i >= s.stopped) {
            s.at[i] = (s.at[i] + kReel - kSpeed[i]) % kReel;   // (down: the window goes up the strip)
        } else if (s.at[i] != s.target[i]) {
            const int d = s.target[i] - s.at[i];
            s.at[i] += std::clamp(d, -kSettle, kSettle);
            settled = false;
            if (s.at[i] == kReel) s.at[i] = s.target[i] = 0;
        }
    }
    if (s.result >= 0) {
        s.shown++;
    } else if (settled) {
        const int p[3] = {Picture(0), Picture(1), Picture(2)};
        const bool two = (p[0] && (p[0] == p[1] || p[0] == p[2])) || (p[1] && p[1] == p[2]);
        s.result = p[0] && p[0] == p[1] && p[1] == p[2] ? kCool : two ? kGood : kBoo;
        s.shown = 0, s.rounds++;
        Sound(ctx, s.result == kCool ? kCoolSound : s.result == kGood ? kGoodSound : kBooSound);
        LOGI("loading game: %d %d %d, %s", p[0], p[1], p[2], s.result == kCool ? "COOL" : s.result == kGood ? "GOOD" : "Booo");
    }
}

// pieces of the picture as the game's four-cornered sprites (0xC92C0: 0x50 bytes of set-up, then its register list:
// the corners, left / right of the top, then of the bottom, 0x18 bytes each from +0x70: colour, (u, v), (x, y, z))
struct Draw {
    X86Context& ctx;
    uint32_t start, at, end;
    explicit Draw(X86Context& c) : ctx(c) {
        start = g_low + (R32(kBuffer) & 1) * kBufSize;
        at = start + 0x10, end = start + kBufSize;
    }
    uint32_t Quad(uint64_t tex, int u, int v, int w, int h, int x, int y, int dw, int dh, uint8_t c) {
        if (at + kQuadSize > end) return 0;
        const uint32_t q = at;
        at += kQuadSize;
        CallGuest(ctx, kQuad, {q, uint32_t(tex), uint32_t(tex >> 32), uint32_t(x), uint32_t(y), kZ, uint32_t(dw), uint32_t(dh),
                               uint32_t(u), uint32_t(v), uint32_t(w), uint32_t(h), 2, 1, 1});
        for (uint32_t k = 0; k < 4; k++) {
            const uint32_t p = q + 0x70 + 0x18 * k;
            G<uint8_t>(p) = G<uint8_t>(p + 1) = G<uint8_t>(p + 2) = c;
            G<uint8_t>(p + 3) = 0x80;
            G<float>(p + 4) = 1.0f;
        }
        return q;
    }
    // the strip from `from`, `n` long (16ths of a texel), upright at (x, y16), twice its size: along the strip is down,
    // across it, from its bottom, is right. Read from the strip only: nothing beside it bleeds in
    void Strip(uint64_t tex, int from, int n, int x, int y16, uint8_t c) {
        if (n <= 0) return;
        const uint32_t q = Quad(tex, 0, 48, 128, 16, x, y16 / 16, 32, 32, c);
        if (!q) return;
        for (uint32_t k = 0; k < 4; k++) {
            const uint32_t p = q + 0x78 + 0x18 * k;
            const bool right = k & 1, low = k & 2;
            G<uint16_t>(p) = uint16_t(from + (low ? n : 0) + 8), G<uint16_t>(p + 2) = uint16_t((right ? 48 : 64) * 16 + 8);
            G<uint16_t>(p + 8) = uint16_t((x + (right ? 32 : 0)) * 16), G<uint16_t>(p + 10) = uint16_t(y16 + (low ? n * 2 : 0));
        }
    }
    // a word of the sheet, w texels of it, as the stage name is drawn: its background black over a flat blue (a cell of
    // the reel strip has it), its letters clear. On this black screen only the letters are left
    void Stencil(uint64_t colours, uint64_t shade, int u, int v, int w, int x, int y, uint8_t c) {
        if (!g_words) return;
        Quad(colours, 16, 48, 6, 2, x + 1, y + 1, w * 2 - 2, 30, c);
        Quad(shade, u, v, w, 16, x, y, w * 2, 32, 0x80);
    }
    void Word(uint64_t colours, uint64_t shade, int word, int w, int x, int y, uint8_t c) {
        Stencil(colours, shade, 256, 16 * word, w, x, y, c);
    }
    // a line of the game's font, as "Now Loading"
    void Text(const char* t, int x, int y) {
        const uint32_t n = uint32_t(std::min<size_t>(std::strlen(t), 20));
        if (!g_str || at + n * kLetter > end) return;
        std::memcpy(::kernel::HostPtr(g_str), t, n);
        G<char>(g_str + n) = 0;
        CallGuest(ctx, kFontSetup, {0x10, 0x18, 0x1E0, 0x18, uint32_t(x), uint32_t(y), kZ});
        CallGuest(ctx, kText, {at, 1, n, 1, g_str});
        at += n * kLetter;
    }
    // a button's picture, 24 x 24: 0 confirm, 9 and 10 Start's halves (0x7F0C0 writes it bare: the set-up and the list's header first)
    void Button(uint32_t button, int x, int y, uint32_t colour = 0x80808080) {
        if (at + 0xE0 > end) return;
        CallGuest(ctx, kSetup, {at, 2, 1, 1});
        G<uint32_t>(at + 0x50) = 0x8001, G<uint32_t>(at + 0x54) = 0x04000000;   // as 0x6D519
        G<uint32_t>(at + 0x58) = 0x31531097, G<uint32_t>(at + 0x5C) = 0xF5315315;
        CallGuest(ctx, kGlyph, {at + 0x60, button, uint32_t(x), uint32_t(y), kZ});
        for (uint32_t k = 0; k < 4; k++) G<uint32_t>(at + 0x60 + 0x18 + 0x18 * k) = colour;
        at += 0xE0;
    }
    void Send() {
        const uint32_t n = (at - start - 0x10) / 16;
        CallGuest(ctx, kPacket, {start, n});
        CallGuest(ctx, kSend, {kLists + (R32(kBuffer) & 1) * 32, start, n + 1, 0, 0, 0});
    }
};

// over the stage name (288..608, 332..396): the word at the left, the reels at the right, twice their size
constexpr int kWordX = 296, kReelX = 494, kReelStep = 36, kPieceY = 296;
constexpr int kNextX = 450, kNextY = 400;   // "Now Loading"'s place

const char* Next() {
    const uint32_t pack = dw3::ServedPack();
    return pack == 1 ? "Weiter" : pack == 2 ? "Suivant" : "Next";
}

void Show(X86Context& ctx) {
    // the picture with its first palette (its colours) and its second (black, see-through where the first is dark), as
    // the screen itself takes them (0x843F6, 0x84577)
    const uint64_t colours = CallGuest64(ctx, kTex0, {320, 128, 0x14, 0}), shade = CallGuest64(ctx, kTex0, {320, 128, 0x14, 1});
    Draw d(ctx);
    const uint8_t light = s.result == kCool && s.shown % 16 < 8 ? 0xF0 : 0x80;   // COOL: it all flashes
    for (int i = 0; i < 3; i++) {
        const int x = kReelX + kReelStep * i, at = s.at[i], first = std::min(kCell, kReel - at);
        const uint8_t c = i < s.stopped ? light : 0x68;
        d.Strip(colours, at, first, x, kPieceY * 16, c);
        d.Strip(colours, 0, kCell - first, x, kPieceY * 16 + first * 2, c);   // the strip's start again
        d.Quad(shade, 128 + 16 * i, 48, 16, 16, x, kPieceY, 32, 32, 0x80);
    }
    if (s.result >= 0) {
        d.Word(colours, shade, s.result, 64, kWordX, kPieceY, light);
    } else if (s.stopped < 3 && (s.pressed || s.idle % 40 < 28)) {
        // "HIT" and its cross; the Xbox controller's A, or the key, in the cross's place, as blue as the letters (X)
        const bool keys = dw3::ButtonIconsKeys(), cross = dw3::ButtonIconsPs() && !keys;
        d.Word(colours, shade, kHit, cross ? 64 : 29, kWordX, kPieceY, 0x80);
        if (keys) d.Button(0, kWordX + 66, kPieceY + 4, kLetterBlue);
        else if (!cross) d.Stencil(colours, shade, kAU, kAV, kAW, kWordX + 62, kPieceY, 0x80);
    }
    if (R32(kState) >= 1) {   // loaded: "Now Loading" clear, Start and "Next" in its place
        const uint32_t text = kScreen + (R32(kBuffer) & 1) * kScreenSize + kLoadingText;
        for (uint32_t i = 0; i < 20; i++)
            for (uint32_t k = 0; k < 4; k++) G<uint8_t>(text + i * kLetter + 0x73 + 0x18 * k) = 0;
        // the game's own Start (button_icons.cpp: Xbox's, PlayStation's, or the player's key for it in the second half)
        d.Button(9, kNextX, kNextY), d.Button(10, kNextX + 24, kNextY);
        d.Text(Next(), kNextX + 54, kNextY);
    }
    d.Send();
}

// the screen stays although loading is done
bool Hold() {
    if (R32(kState) != 1 || !On() || !g_low || s.leave) return false;
    if (s.result >= 0) return s.shown < kResult;
    return s.idle < (s.pressed ? kThinking : kNoPress);
}
}  // namespace

// [[hook]] at 0x84A40, the loading screen's start
void Dw3LoadingGameStart(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    s = Game{};
    Spin();
    if (On()) LoadChime();
}

// [[hook]] at 0x84387, a stage name picture read (ebp: the file, its 4-bit pixels at + 0x40, 160 bytes a row), before it
// goes to the texture: the words' block, (256, 0) 64 x 64, turned inside out, for Draw::Word. Nothing else draws it
void Dw3LoadingGamePicture(X86Context& ctx, uint8_t* base) {
    (void)base;
    auto* p = static_cast<uint8_t*>(::kernel::HostPtr(ctx.ebp + 0x40)) + 128;
    g_words = true;   // Koei's block: clear rows between the words, HIT's H at its place
    for (int i = 0; i < 32; i++) g_words = g_words && !p[160 * 16 + i] && !p[160 * 32 + i] && !p[160 * 48 + i];
    g_words = g_words && p[160 * 8 + 2] == 0xEF;
    if (!g_words) {
        LOGW("loading game: this stage name picture has other words, not shown");
        return;
    }
    for (int y = 0; y < 64; y++)
        for (int i = 0; i < 32; i++) p[160 * y + i] ^= 0xFF;
    // the A, inside out like the words: two pixels a byte, the left one low
    uint8_t* q = p - 128 + 160 * kAV + kAU / 2;
    const auto dot = [](char c) { return 15 - (c <= '9' ? c - '0' : c - 'A' + 10); };
    for (int y = 0; y < 16; y++)
        for (int i = 0; i < kAW / 2; i++) q[160 * y + i] = uint8_t(dot(kA16[y][i * 2]) | dot(kA16[y][i * 2 + 1]) << 4);
}

// [[hook]] at 0x8477B, the end of its frame (0x84660): the band and the stage name are sent
void Dw3LoadingGameFrame(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (!On() || !Ready()) return;
    const uint32_t eax = ctx.eax, ecx = ctx.ecx, edx = ctx.edx;
    if (!s.leave) Step(ctx);
    Show(ctx);
    ctx.eax = eax, ctx.ecx = ecx, ctx.edx = edx;
}

// [[hook]] at 0x8495F and 0x849C7, the loading thread's "is it loaded": true (on to 0x84967, another frame) while the
// game is played
bool Dw3LoadingGameHold(X86Context& ctx, uint8_t* base) {
    (void)ctx, (void)base;
    const bool hold = Hold();
    if (!hold && s.loaded && R32(kState) == 1 && On()) {
        LOGI("loading game: %d rounds, on to the battle%s", s.rounds, s.leave ? " (Start or cancel)" : "");
        s.leave = true;
        s.loaded = false;   // (said once; no more sounds)
    }
    return hold;
}
