// The battle's notices and dialogue with three or four screens (X, 29 Dec 2026): the game's strip runs over the
// map and both lower screens, so a small box takes its place where nobody's character stands: right under the map where the
// four screens meet, or beside it in the quarter three leave free. Its look is Dynasty Warriors: Origins': the speaker's face
// stands on a thin line, the name beside it, the text under it on a dark ground that fades out. A notice has neither face nor
// name, its line is in the message's colour and its text centred. One or two players keep the strip.
//
// The game's window: 0xC7BF0 / 0xC7D50 (a string: English / Japanese) lay the letters out, 0xC7E40 counts its time, 0xC7EC0
// draws it. Somebody's words come as ESC G3 (or G1, an enemy) name ESC G7 "words", in every language: the name is taken from
// there. The letters are the game's own, at the size it lays them out for, drawn at half (four_views.cpp's DrawMessage).
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <string>

#include "core/log.h"
#include "game/four_message.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"

namespace {
using ::kernel::CallGuest;
using ::kernel::G;
using ::kernel::R32;

constexpr uint32_t kState = 0x58C040, kColour = 0x58C04C, kPulse = 0x58C050, kAge = 0x58C054, kStateAge = 0x58C058, kFace = 0x58C05C;
constexpr uint32_t kNobody = 0x39, kBuffer = 0x5982A0, kLists = 0x456BC0, kZ = 0xFFE4;
constexpr uint32_t kPacket = 0xC8B60, kSend = 0xE7390, kFlat = 0xC9050, kSprite = 0xC9460, kPicture = 0x8A100, kLoadFace = 0x894E0;
constexpr uint32_t kSheet = 0xC8C40, kTextBox = 0x80030, kLatin = 0x7F3F0, kKanji = 0x7F650;
constexpr uint32_t kFlatSize = 0xB0, kSpriteSize = 0xA0, kLetterSize = 0x80, kSheetSize = 0x60;
constexpr uint32_t kNameLetters = 40, kLetters = 160, kStringSize = 512;
constexpr uint32_t kGroundSize = 0x10 + 6 * kFlatSize, kFaceSize = 0x10 + kSpriteSize;
constexpr uint32_t kNameSize = 0x10 + kSheetSize + kNameLetters * kLetterSize, kWordsSize = 0x10 + kSheetSize + kLetters * kLetterSize;
constexpr uint32_t kFrameMemory = kGroundSize + kFaceSize + kNameSize + kWordsSize;

constexpr int kHead = 28, kLine = 2, kEdge = 12, kFaceW = 62, kFaceH = 78;   // the line under the name; the room beside the text

struct Message {
    std::string name, words;   // as the letters' routine takes them (ESC G n: a colour)
    char side = 0;             // the name's colour
} g_message;

uint32_t g_mem = 0, g_string = 0;
bool Memory() {
    static bool tried = false;
    if (tried) return g_mem != 0;
    tried = true;
    uint32_t at = 0, size = 2 * kFrameMemory;   // low memory, as guard_pause.cpp's
    g_string = mem::AllocSystem(kStringSize, 16);
    if (!g_string || mem::AllocateVirtual(at, size, mem::kMemReserve | mem::kMemCommit, 4 /* PAGE_READWRITE */) != 0 || !at || at + size > 0x10000000u) {
        LOGW("four message: no low memory (%08X), the game's window stays", at);
        return false;
    }
    g_mem = at;
    return true;
}

bool IsKanji(const std::string& s) {   // Shift-JIS (the accented letters are 0xA0 to 0xB7)
    return std::any_of(s.begin(), s.end(), [](char c) { return (uint8_t(c) >= 0x81 && uint8_t(c) <= 0x9F) || (uint8_t(c) >= 0xE0 && uint8_t(c) <= 0xFC); });
}
bool Starts(const std::string& s, const char* with) { return s.rfind(with, 0) == 0; }
bool Ends(const std::string& s, const char* with) {
    const size_t n = std::strlen(with);
    return s.size() >= n && !s.compare(s.size() - n, n, with);
}

// the text as posted: whose words, or a notice
Message Read(const std::string& s) {
    constexpr const char *kPlain = "\x1BG7", *kOpen = "\x81\x75", *kClose = "\x81\x76";   // the Japanese quotation marks
    Message m;
    m.words = s;
    if (s.size() < 4 || s[0] != 0x1B || s[1] != 'G') return m;
    const size_t end = s.find('\x1B', 3);
    if (end == std::string::npos || end == 3 || s.compare(end, 3, kPlain)) return m;
    std::string words = s.substr(end + 3);
    while (!words.empty() && words[0] == ' ') words.erase(0, 1);
    const bool latin = Starts(words, "\"");
    if (!latin && !Starts(words, kOpen)) return m;
    words.erase(0, latin ? 1 : 2);
    while (!words.empty() && (words.back() == ' ' || words.back() == '\n')) words.pop_back();
    if (Ends(words, latin ? "\"" : kClose)) words.resize(words.size() - (latin ? 1 : 2));
    m.name = s.substr(3, end - 3), m.side = s[2], m.words = words;
    return m;
}
void Keep(uint32_t va) {
    std::string s;
    for (uint32_t i = 0; va && i < kStringSize - 1; i++) {
        const char c = G<char>(va + i);
        if (!c) break;
        s += c;
    }
    g_message = Read(s);
}

void Send(X86Context& ctx, uint32_t packet, uint32_t size) {
    CallGuest(ctx, kPacket, {packet, size / 16 - 1});
    CallGuest(ctx, kSend, {kLists + (R32(kBuffer) & 1) * 0x20, packet, size / 16, 0, 0, 0});
}
struct Rgb { uint8_t r, g, b; };
// a flat piece, its alpha (0x80: solid) going from the left edge's to the right one's
void Flat(X86Context& ctx, uint32_t& at, int x, int y, int w, int h, Rgb c, float left, float right) {
    CallGuest(ctx, kFlat, {at, uint32_t(x), uint32_t(y), kZ, uint32_t(w), uint32_t(h), 2, 1});
    for (uint32_t n = 0; n < 4; n++) {   // upper left, upper right, lower left, lower right
        const uint32_t v = at + 0x68 + n * 0x10;
        G<uint8_t>(v) = c.r, G<uint8_t>(v + 1) = c.g, G<uint8_t>(v + 2) = c.b, G<uint8_t>(v + 3) = uint8_t((n & 1 ? right : left) * 0x80);
    }
    at += kFlatSize;
}
// ... fading out at the right end, or at both
void Fading(X86Context& ctx, uint32_t& at, int x, int y, int w, int h, Rgb c, float alpha, bool both) {
    const int end = both ? w * 22 / 100 : w * 28 / 100, start = both ? end : 0;
    if (both) Flat(ctx, at, x, y, start, h, c, 0, alpha);
    Flat(ctx, at, x + start, y, w - start - end, h, c, alpha, alpha);
    Flat(ctx, at, x + w - end, y, end, h, c, alpha, 0);
}

struct Letters {
    uint32_t packet = 0, first = 0, count = 0;
    int rows = 0;
    int16_t& X(uint32_t i, uint32_t corner) const { return G<int16_t>(first + i * kLetterSize + 0x28 + corner * 0x18); }
    int16_t Y(uint32_t i) const { return G<int16_t>(first + i * kLetterSize + 0x2A); }
    uint8_t* Colour(uint32_t i, uint32_t corner) const { return static_cast<uint8_t*>(::kernel::HostPtr(first + i * kLetterSize + 0x18 + corner * 0x18)); }
};
// s from (x, y) on, wrapped at `wide`: the game's letters `size` wide and `line` high, kanji square
Letters Lay(X86Context& ctx, uint32_t packet, uint32_t most, const std::string& s, int x, int y, int wide, int size, int line) {
    Letters l;
    l.packet = packet, l.first = packet + 0x10 + kSheetSize;
    std::memcpy(::kernel::HostPtr(g_string), s.c_str(), std::min<size_t>(s.size() + 1, kStringSize - 1));
    G<char>(g_string + kStringSize - 1) = 0;
    for (uint32_t i = 0; i < most; i++) std::memset(::kernel::HostPtr(l.first + i * kLetterSize), 0, kLetterSize);
    const bool kanji = IsKanji(s);
    CallGuest(ctx, kTextBox, {uint32_t(kanji ? line : size), uint32_t(line), uint32_t(wide), uint32_t(line * 8), uint32_t(x), uint32_t(y), kZ});
    l.count = std::min(CallGuest(ctx, kanji ? kKanji : kLatin, {l.first, 0, most, 0, g_string}), most);
    for (uint32_t i = 0; i < l.count; i++) l.rows = std::max(l.rows, (l.Y(i) / 16 - y) / line + 1);
    return l;
}
// the allies' blue, the enemies' red and the plain letters (0x1D3760's) lighter: this ground is darker than the game's strip
void Lighten(const Letters& l) {
    constexpr struct { uint8_t was[3], top[3], bottom[3]; } kLighter[] = {{{0x20, 0x20, 0x80}, {0x58, 0x6C, 0x80}, {0x34, 0x50, 0x80}},
                                                                         {{0x80, 0x20, 0x20}, {0x80, 0x64, 0x64}, {0x80, 0x38, 0x3C}},
                                                                         {{0x60, 0x60, 0x60}, {0x76, 0x76, 0x76}, {0x72, 0x72, 0x72}}};
    for (uint32_t i = 0; i < l.count; i++)
        for (const auto& k : kLighter)
            if (!std::memcmp(l.Colour(i, 2), k.was, 3)) {
                for (uint32_t c = 0; c < 4; c++) std::memcpy(l.Colour(i, c), c < 2 ? k.top : k.bottom, 3);
                break;
            }
}
void SendLetters(X86Context& ctx, const Letters& l, float alpha) {
    if (!l.count) return;
    Lighten(l);
    for (uint32_t i = 0; i < l.count; i++)
        for (uint32_t c = 0; c < 4; c++) l.Colour(i, c)[3] = uint8_t(alpha * 0x80);
    CallGuest(ctx, kSheet, {l.packet + 0x10, 2, 1, 1});   // as the game's window has it (0xC8A92)
    const uint32_t tag = l.packet + 0x60;
    ::kernel::W32(tag, l.count | 0x8000), ::kernel::W32(tag + 4, 0x4000000), ::kernel::W32(tag + 8, 0x31531097), ::kernel::W32(tag + 12, 0xF5315315);
    Send(ctx, l.packet, 0x10 + kSheetSize + l.count * kLetterSize);
}

// the message's colour, going to and fro as the strip's does, as bright as a thin line needs it
Rgb LineColour() {
    constexpr Rgb kLines[4] = {{0xD2, 0xD2, 0xD2}, {0x50, 0x80, 0xF5}, {0xE6, 0xD2, 0x3C}, {0xF0, 0x37, 0x4B}};   // 0x1D713C's: grey, blue, yellow, red
    const Rgb c = kLines[std::min(R32(kColour), 3u)];
    if (!R32(kPulse)) return c;
    const uint32_t age = R32(kAge) & 31, up = age > 16 ? 32 - age : age;
    const auto part = [&](uint8_t v) { return uint8_t(v * (24 + up) / 40); };
    return {part(c.r), part(c.g), part(c.b)};
}
}  // namespace

namespace dw3 {
// puts it on the list of what is drawn, in a layout of its own: `width` wide around kMessageMiddle, from kMessageTop down.
// False: the game's own window is to be drawn
bool FourMessage(X86Context& ctx, int width, int& height) {
    height = 0;
    if (!Memory()) return false;
    const uint32_t state = R32(kState);
    if (!state || state > 3) return true;
    const float age = float(R32(kStateAge)), alpha = std::clamp(state == 1 ? age / 10 : state == 3 ? 1 - age / 14 : 1.0f, 0.0f, 1.0f);
    const uint32_t face = R32(kFace);
    const bool spoken = face < kNobody || !g_message.name.empty();

    const X86Context saved = ctx;
    const uint32_t ground = g_mem + (R32(kBuffer) & 1) * kFrameMemory, picture = ground + kGroundSize, name = picture + kFaceSize, words = name + kNameSize;
    const int left = kMessageMiddle - width / 2, top = kMessageTop, line = top + (spoken ? kHead : 0), text = line + kLine + 4;
    const Letters l = Lay(ctx, words, kLetters, g_message.words, left + kEdge, text, width - 2 * kEdge, 14, 22);
    if (!spoken)   // each row in the middle
        for (uint32_t i = 0; i < l.count;) {
            uint32_t end = i;
            int from = 0x7FFF, to = -0x7FFF;
            for (; end < l.count && l.Y(end) == l.Y(i); end++) from = std::min<int>(from, l.X(end, 0)), to = std::max<int>(to, l.X(end, 1));
            const int by = kMessageMiddle * 16 - (from + to) / 2;
            for (; i < end; i++)
                for (uint32_t c = 0; c < 4; c++) l.X(i, c) = int16_t(l.X(i, c) + by);
        }
    height = text + l.rows * 22 + 6 - top;

    uint32_t at = ground + 0x10;
    Fading(ctx, at, left, top, width, height, {14, 14, 18}, 0.72f * alpha, !spoken);
    Fading(ctx, at, left, line, width, kLine, spoken ? Rgb{0xD7, 0xD7, 0xD7} : LineColour(), alpha, !spoken);
    Send(ctx, ground, at - ground);

    if (face < kNobody) {
        CallGuest(ctx, kLoadFace, {face, 0});
        const uint32_t s = picture + 0x10;
        const uint64_t tex = ::kernel::CallGuest64(ctx, kPicture, {0x40, 0x50, 0x13});
        CallGuest(ctx, kSprite, {s, uint32_t(tex), uint32_t(tex >> 32), 0, 0, kZ, 0, 0, 0x40, 0x50, 2, 0, 1});
        const int x = left + 2, y = line - kFaceH;
        G<int16_t>(s + 0x80) = int16_t(x * 16), G<int16_t>(s + 0x82) = int16_t(y * 16);
        G<int16_t>(s + 0x90) = int16_t((x + kFaceW) * 16), G<int16_t>(s + 0x92) = int16_t((y + kFaceH) * 16);
        G<uint8_t>(s + 0x73) = uint8_t(alpha * 0x80);
        Send(ctx, picture, kFaceSize);
    }
    if (!g_message.name.empty()) {
        const std::string s = std::string("\x1BG") + g_message.side + g_message.name;
        const Letters n = Lay(ctx, name, kNameLetters, s, left + (face < kNobody ? kFaceW + 9 : kEdge), top + 5, 400, 13, 20);
        SendLetters(ctx, n, alpha);
    }
    SendLetters(ctx, l, alpha);
    static int logged = 0;
    if (state == 1 && R32(kStateAge) == 1 && logged++ < 40)
        LOGI("four message: %s, face %u, colour %u, %u letters in %d rows, %d high", !g_message.name.empty() ? g_message.name.c_str() : spoken ? "(no name)" : "a notice",
             face, R32(kColour), l.count, l.rows, height);
    ctx = saved;
    return true;
}
}  // namespace dw3

// [[hook]] at 0xC7BF8, a message posted (esi: its text)
void Dw3FourMessageText(X86Context& ctx, uint8_t* base) {
    (void)base;
    Keep(ctx.esi);
}

// [[hook]] at 0xC7D81, ... a Japanese one ([ebp + 0x18])
void Dw3FourMessageTextJp(X86Context& ctx, uint8_t* base) {
    (void)base;
    Keep(R32(ctx.ebp + 0x18));
}
