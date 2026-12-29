// XL's music in the music player (Options, Database), with XL mode on: a 39th entry, track 38, "Special Stage:
// CHAM-BA-RA" (XL's Cham-ba-ra; tools\xl\port_music.py writes bg38.wav, the overlay serves it). XL puts Cham-ba-ra at
// 37 in place of Over the Blue Dragon; here 37 stays and Cham-ba-ra comes after it. (Track 23's XL title, -DW BIG FAT
// MIX-, and 24's, -DW ANCIENT MIX-, are text edits in the overlay.)
// The player is menu 4, item 3: its option count is at 0x245334 (38); the cursor ([0x454120] + 0x28C0) is the track;
// the list's tables have 38 entries each and other data right after them, so entry 38 is supplied here:
// - three strings per entry at 0x23D750 (where it plays, title, second title line), the number labels at 0x23D918
// - the unlock bit per entry at 0x1D61C8 (38: always unlocked)
// - the music path per track at 0x218458 and the loop point per track at 0x1D1A08 (play function 0x17390); the player
//   picks the track as cursor % 38 (0x9C885)
// Loop points: the play function passes the track's loop block from 0x1D1A08 (72 byte blocks of 64 samples; 0 = the
// whole file) and the music stream seeks there at the file's end (0x82B44, offset = block * 72 from 0x82F9C). Track 38
// read past the table (into the path strings), so this passed 37's 0, and bg23 / bg24 kept the stock mixes' points: XL's
// loop starts (BGM.BNS headers, tools\xl\port_music.py, which lays the files out for them) are in kLoops, used while
// the overlay serves the file.
// A real Xbox would need these tables moved (later).
#include <cstdint>
#include <cstring>

#include "common/settings_ui.h"
#include "game/battle_music.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
bool PackChanged(uint32_t& seen);   // src/game/lang_german.cpp: a pack switched since seen (seen updated)
}

namespace dw3 {
bool XlMusicServed(const char* name);   // src/game/xl_mode.cpp: the overlay serves this bgNN.wav now
const char* GermanFormat(const char* en);   // src/game/lang_german.cpp: the pack's line, else en
}

namespace {

// XL's loop block per music file (tools\xl\port_music.py prints them; regenerate both together)
struct Loop {
    uint32_t track;
    const char* file;
    uint32_t block;
};
constexpr Loop kLoops[] = {
    {23, "bg23.wav", 8247},    // Theme of Lu Bu -Big Fat Mix-: 11.968 s (the Terrible Mix's 16058 before)
    {24, "bg24.wav", 1},       // OPENING -DW ANCIENT MIX-: XL's frame 1 (the stock 0 before)
    {38, "bg38.wav", 20062},   // Cham-ba-ra: 29.115 s (the whole file before)
};

constexpr uint32_t kMenu = 0x454120, kCursor = 0x28C0, kPlaying = 0x28C4;
constexpr uint32_t kCount = 0x245334, kStockCount = 38, kTrack = 38;
constexpr uint32_t kAlways = 38;  // the unlock table's "always unlocked"

uint32_t Str(const char* s) {
    uint32_t a = mem::AllocSystem(uint32_t(std::strlen(s) + 1), 16);
    std::memcpy(::kernel::HostPtr(a), s, std::strlen(s) + 1);
    return a;
}

struct Strings {
    uint32_t where = Str(dw3::GermanFormat("Special Stage")), title = Str("CHAM-BA-RA"), number = Str("38.");
    uint32_t path = Str("d:\\media\\sounds\\bg38.wav");
};

Strings& S() {
    static Strings s;
    static uint32_t seen = 0;
    if (dw3::PackChanged(seen)) s.where = Str(dw3::GermanFormat("Special Stage"));   // (a pack switched)
    return s;
}

bool On() { return dw3::XlMode(); }

uint32_t Cursor() { return ::kernel::R32(::kernel::R32(kMenu) + kCursor); }

}  // namespace

// [[hook]] at 0x9CB2A, the list's number label (edx) for the entry in ecx; also keeps the option count: 39 in XL mode
void Dw3XlMusicLabel(X86Context& ctx, uint8_t* base) {
    (void)base;
    ::kernel::W32(kCount, On() ? kStockCount + 1 : kStockCount);
    if (On() && ctx.ecx == kTrack) ctx.edx = S().number;
}

// [[hook]] at 0x9C84A, 0x9C8A7 and 0x9CB49: the unlock bit (ecx) of the entry in eax
void Dw3XlMusicUnlock(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (On() && ctx.eax == kTrack) ctx.ecx = kAlways;
}

// [[hook]] at 0x9CC01: the unlock bit (ecx) of the entry under the cursor
void Dw3XlMusicUnlockCursor(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (On() && Cursor() == kTrack) ctx.ecx = kAlways;
}

// [[hook]] at 0x9C88E: the track to play (edx, the cursor % 38)
void Dw3XlMusicPick(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (On() && Cursor() == kTrack) ctx.edx = kTrack;
}

// [[hook]] at 0x9CCE7 (on_true 0x9CCF0): the now-playing panel is skipped for tracks past 37 (eax, the playing entry);
// entry 38 gets it too
bool Dw3XlMusicPanel(X86Context& ctx, uint8_t* base) {
    (void)base;
    return On() && ctx.eax == kTrack;
}

// [[hook]] at 0x9CBA9 and 0x9CD2E: where the entry (eax = entry * 3) plays (ecx)
void Dw3XlMusicWhere(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (On() && ctx.eax == kTrack * 3) ctx.ecx = S().where;
}

// [[hook]] at 0x9CD5E: the playing entry's second title line (ecx; eax = entry * 12): none
void Dw3XlMusicLine2(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (On() && ctx.eax == kTrack * 12) ctx.ecx = 0;
}

// [[hook]] at 0x9CD8C: the playing entry's title (edx; eax = entry * 12)
void Dw3XlMusicTitle(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (On() && ctx.eax == kTrack * 12) ctx.edx = S().title;
}

// [[hook]] at 0x173F1, the play function: the track's path (edx) and loop block (ecx) for esi: track 38's path, and
// XL's loop block for a file the overlay serves (track 38's past the table: 0 if bg38.wav is missing)
void Dw3XlMusicPath(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (dw3::BattleMusicPath(ctx)) return;   // src/game/battle_music.cpp: the battle's chosen track
    if (ctx.esi == kTrack) ctx.edx = S().path, ctx.ecx = 0;
    for (const Loop& l : kLoops)
        if (ctx.esi == l.track && dw3::XlMusicServed(l.file)) ctx.ecx = l.block;
}
