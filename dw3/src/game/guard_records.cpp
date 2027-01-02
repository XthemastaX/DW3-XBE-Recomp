// The records of challenges played by two to four (27 Dec 2026): a top 10 of its own for
// every challenge and every number of players, beside the ones for one player, which these runs never touch.
//
// Time Attack and Speed Demon: the time, the shortest first, only when the goal was reached; Endurance and Balancing Act: the K.O.s
// of all together; Combo Mania: the best score; Ironman: the team's total. Who played is kept with it, and who won the race or had the
// best score. A run the autopilot had a part in is left out.
//
// The page after a run (0xB7A30: a medal, a name and a value on each of ten plates) and Options > Ranking (xl_rank_pages.cpp, Up and
// Down there) show everyone's face where the name is for one: the pause page's pictures, loaded once at the start of the game, each
// uploaded to the same place just before it is drawn (0x894E0). Its frame has the player's colour, the winner's a golden edge.
//
// Kept at the end of xl_items.bin (xl_items.cpp): "GREC", the version, how many, then 12 bytes each.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <istream>
#include <ostream>
#include <vector>

#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"

namespace dw3 {
bool GuardChallenge();                       // guard_challenge.cpp: a challenge for two to four, from the select to its results
int ChallengeParty(uint8_t officer[4]);      // ... how many play it, and as whom
int ChallengeBest();                         // ... who was first in the goal or has the best score, 1 to 4, 0 nobody alone
bool ChallengeByMachine();                   // ... the autopilot had a part in the run
void CostumeFaceDraw(X86Context& ctx, uint32_t face, bool grey, uint32_t costume);   // xl_costume_select.cpp
}
void XlItemsChanged();   // xl_items.cpp

namespace {
using ::kernel::CallGuest;
using ::kernel::G;
using ::kernel::R32;
using ::kernel::W32;

constexpr int kLists = 6, kPlaces = 10;   // Endurance, Time Attack, Speed Demon, Balancing Act, Combo Mania, Ironman: the pages' categories 3 to 8
constexpr uint32_t kMagic = 0x43455247;   // "GREC"
struct Run {
    uint8_t officer[4] = {0xFF, 0xFF, 0xFF, 0xFF};
    uint8_t winner = 0;   // 1 to 4
    bool there = false;
    uint32_t value = 0;
};
Run g_runs[kLists][3][kPlaces];   // by 2, 3, 4 players
struct { int list = -1, players = 0, place = -1; } g_last;   // the run just played
bool g_kept = false;              // it was looked at
bool g_page = false;              // the page after a run shows these

bool ByTime(int list) { return list == 1 || list == 2; }
const Run* Get(int list, int players, int place) {
    if (list < 0 || list >= kLists || players < 2 || players > 4 || place < 0 || place >= kPlaces) return nullptr;
    const Run& r = g_runs[list][players - 2][place];
    return r.there ? &r : nullptr;
}

// ---- drawing ----
constexpr uint32_t kSprite = 0xC9460, kFlat = 0xC9050, kPacket = 0xC8B60, kSend = 0xE7390, kDigits = 0x8A3A0, kPicture = 0x8A100;
constexpr uint32_t kBuffer = 0x5982A0, kSendLists = 0x456BC0, kRows = 0x238778, kRowSize = 15, kOfficers = 0x29, kFaces = 57;
constexpr uint32_t kFlatSize = 0xB0, kSpriteSize = 0xA0, kLetters = 9;
constexpr uint32_t kFaceSize = 0x10 + 3 * kFlatSize + 0x10 + kSpriteSize, kWordsSize = 0x10 + kLetters * kSpriteSize;
constexpr uint32_t kFrameMemory = 4 * kPlaces * kFaceSize + kWordsSize;
constexpr uint8_t kColours[4][3] = {{0x60, 0xF0, 0x60}, {0xFF, 0xA0, 0x30}, {0x50, 0xD0, 0xFF}, {0xFF, 0x70, 0xD8}};   // settings_ui.cpp's
constexpr uint32_t kCropU = 6, kCropV = 4, kCropW = 54, kCropH = 60;   // of 64 x 80: the head

uint32_t g_mem = 0, g_text = 0;
bool Memory() {
    static bool tried = false;
    if (tried) return g_mem != 0;
    tried = true;
    uint32_t at = 0, size = 2 * kFrameMemory;   // low memory, as guard_pause.cpp's
    g_text = mem::AllocSystem(16, 16);
    if (!g_text || mem::AllocateVirtual(at, size, mem::kMemReserve | mem::kMemCommit, 4 /* PAGE_READWRITE */) != 0 || !at || at + size > 0x10000000u) {
        LOGW("guard records: no low memory (%08X), no faces", at);
        return false;
    }
    g_mem = at;
    return true;
}
void Send(X86Context& ctx, uint32_t packet, uint32_t size) {
    CallGuest(ctx, kPacket, {packet, size / 16 - 1});
    CallGuest(ctx, kSend, {kSendLists + (R32(kBuffer) & 1) * 32, packet, size / 16, 0, 0, 0});
}
void Flat(X86Context& ctx, uint32_t& at, int x, int y, int w, int h, uint32_t z, uint8_t r, uint8_t g, uint8_t b) {
    CallGuest(ctx, kFlat, {at, uint32_t(x), uint32_t(y), z, uint32_t(w), uint32_t(h), 2, 1});
    for (uint32_t c = at + 0x68; c < at + 0xA8; c += 0x10) G<uint8_t>(c) = r, G<uint8_t>(c + 1) = g, G<uint8_t>(c + 2) = b, G<uint8_t>(c + 3) = 0x80;
    at += kFlatSize;
}
// a run's faces from (x, y) on, each w x h with a border of 1 around it, `next` apart; n: its place, for the memory
void Faces(X86Context& ctx, const Run& run, int n, int x, int y, int w, int h, int next, uint32_t z) {
    const uint32_t mine = g_mem + (R32(kBuffer) & 1) * kFrameMemory + uint32_t(n) * 4 * kFaceSize;
    for (int p = 0; p < 4; p++, x += next) {
        const uint8_t officer = run.officer[p];
        if (officer == 0xFF) break;
        const uint32_t packet = mine + uint32_t(p) * kFaceSize;
        uint32_t at = packet + 0x10;
        const uint8_t* c = kColours[p];
        if (run.winner == p + 1) Flat(ctx, at, x - 3, y - 3, w + 6, h + 6, z, 0xFF, 0xD0, 0x20);
        Flat(ctx, at, x - 1, y - 1, w + 2, h + 2, z, c[0], c[1], c[2]);
        Flat(ctx, at, x, y, w, h, z, 0x10, 0x10, 0x18);
        Send(ctx, packet, at - packet);
        const uint32_t face = officer < kOfficers ? G<uint8_t>(kRows + officer * kRowSize + 2) : kFaces;
        if (face >= kFaces) continue;   // an NPC: the frame alone
        const uint32_t picture = packet + 0x10 + 3 * kFlatSize, s = picture + 0x10;
        const uint64_t tex = ::kernel::CallGuest64(ctx, kPicture, {0x40, 0x50, 0x13});
        CallGuest(ctx, kSprite, {s, uint32_t(tex), uint32_t(tex >> 32), 0, 0, z, kCropU, kCropV, kCropW, kCropH, 2, 0, 1});
        G<uint16_t>(s + 0x80) = uint16_t(x * 16), G<uint16_t>(s + 0x82) = uint16_t(y * 16);
        G<uint16_t>(s + 0x90) = uint16_t((x + w) * 16), G<uint16_t>(s + 0x92) = uint16_t((y + h) * 16);
        dw3::CostumeFaceDraw(ctx, face, false, 0);
        Send(ctx, picture, 0x10 + kSpriteSize);
    }
}
}  // namespace

namespace dw3 {
void GuardRecordsNewRun() { g_kept = false, g_last = {}; }
// a run is over: into its list. False: it doesn't count (or did already)
bool GuardRecord(int list, uint32_t value) {
    if (g_kept || list < 0 || list >= kLists || !GuardChallenge()) return false;
    g_kept = true;
    g_last = {};
    Run run;
    const int players = ChallengeParty(run.officer);
    if (ChallengeByMachine()) {
        LOGI("guard records: list %d, %d players, %u: the autopilot played, not kept", list, players, value);
        return false;
    }
    if (!value || players < 2 || players > 4) return false;
    run.there = true, run.value = value;
    if (list == 2 || list == 4) run.winner = uint8_t(ChallengeBest());
    Run* all = g_runs[list][players - 2];
    int at = 0;   // under those as good
    while (at < kPlaces && all[at].there && (ByTime(list) ? all[at].value <= value : all[at].value >= value)) at++;
    g_last = {list, players, at < kPlaces ? at : -1};
    LOGI("guard records: list %d, %d players, %u: place %d (officers %u %u %u %u, winner %u)", list, players, value, at + 1, run.officer[0],
         run.officer[1], run.officer[2], run.officer[3], run.winner);
    if (at < kPlaces) {
        for (int i = kPlaces - 1; i > at; i--) all[i] = all[i - 1];
        all[at] = run;
        XlItemsChanged();
    }
    return true;
}
// the best of the list for as many as play now, 0 it is empty
uint32_t GuardRecordBest(int list) {
    uint8_t officer[4];
    const Run* r = Get(list, ChallengeParty(officer), 0);
    return r ? r->value : 0;
}
// Options > Ranking: a place's value, false it is empty
bool GuardRecordAt(int list, int players, int place, uint32_t& value) {
    const Run* r = Get(list, players, place);
    if (r) value = r->value;
    return r != nullptr;
}
// ... its faces, at the end of the screen's picture (row by row 28 apart, the name's place)
void GuardRecordsDraw(X86Context& ctx, int list, int players) {
    if (!Memory()) return;
    const X86Context saved = ctx;
    for (int i = 0; i < kPlaces; i++)
        if (const Run* r = Get(list, players, i)) Faces(ctx, *r, i, int(R32(0x23ED10)) + 0x36, int(R32(0x23ED14)) + 28 * i + 3, 20, 22, 29, 0x2A);
    ctx = saved;
}
// the page after a run, its table (category cat) about to be filled: this run's list
bool GuardRecordsBuild(int cat) {
    constexpr uint32_t kCat = 0x5479FC, kName = 0x547A48, kValue = 0x5478B4, kFlag = 0x5479C4, kNumber = 0x547A04;
    const int list = cat - 3;
    g_page = GuardChallenge() && list >= 0 && list < kLists;
    if (!g_page) return false;
    uint8_t officer[4];
    const int players = ChallengeParty(officer);
    W32(kCat, uint32_t(cat));
    for (int i = 0; i < kPlaces; i++) {
        const Run* r = Get(list, players, i);
        W32(kName + 4 * i, 0x100);   // none: the faces are there
        W32(kValue + 4 * i, r ? r->value : 0x40000000u + i);   // (two alike would have one number)
        W32(kFlag + 4 * i, g_last.list == list && g_last.place == i ? 0 : 2);
        W32(kNumber + 4 * i, uint32_t(i));
    }
    LOGI("guard records: the ranking page, list %d for %d players", list, players);
    return true;
}

void GuardRecordsWrite(std::ostream& f) {
    std::vector<uint8_t> d;
    for (int l = 0; l < kLists; l++)
        for (int p = 2; p <= 4; p++)
            for (int i = 0; i < kPlaces; i++)
                if (const Run* r = Get(l, p, i)) {
                    const uint8_t e[12] = {uint8_t(l), uint8_t(p), uint8_t(i), r->winner, r->officer[0], r->officer[1], r->officer[2], r->officer[3],
                                           uint8_t(r->value), uint8_t(r->value >> 8), uint8_t(r->value >> 16), uint8_t(r->value >> 24)};
                    d.insert(d.end(), e, e + 12);
                }
    const uint32_t head[3] = {kMagic, 1, uint32_t(d.size() / 12)};
    f.write(reinterpret_cast<const char*>(head), sizeof(head));
    f.write(reinterpret_cast<const char*>(d.data()), std::streamsize(d.size()));
}
void GuardRecordsClear() {
    for (auto& list : g_runs)
        for (auto& players : list)
            for (Run& r : players) r = {};
}
void GuardRecordsRead(std::istream& f) {
    GuardRecordsClear();
    uint32_t head[3];
    if (!f.read(reinterpret_cast<char*>(head), sizeof(head)) || head[0] != kMagic || head[1] != 1 || head[2] > kLists * 3 * kPlaces) return;
    for (uint32_t n = 0; n < head[2]; n++) {
        uint8_t e[12];
        if (!f.read(reinterpret_cast<char*>(e), sizeof(e))) return;
        if (e[0] >= kLists || e[1] < 2 || e[1] > 4 || e[2] >= kPlaces || e[3] > 4) continue;
        Run& r = g_runs[e[0]][e[1] - 2][e[2]];
        r.winner = e[3], r.there = true;
        std::memcpy(r.officer, e + 4, 4);
        r.value = uint32_t(e[8]) | uint32_t(e[9]) << 8 | uint32_t(e[10]) << 16 | uint32_t(e[11]) << 24;
    }
}
}  // namespace dw3

// [[hook]] at 0xB7ECF, the page after a run: a place's value as text (at esp + 0x34; the place at esp + 0x10): an empty one
void Dw3GuardRecordsValue(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t i = R32(ctx.esp + 0x10);
    if (g_page && i < kPlaces && R32(0x5478B4 + 4 * i) == 0x40000000u + i) std::memcpy(::kernel::HostPtr(ctx.esp + 0x34), "      --", 9);
}

// [[hook]] at 0xB7F6A, a place's 1P or 2P badge (eax: two play): all have a face here
void Dw3GuardRecordsBadge(X86Context& ctx, uint8_t* base) {
    (void)base;
    if (g_page) ctx.eax = 0;
}

// [[hook]] at 0xB8076, that page sent: how many play, everyone's faces on the plates (two columns of five, sliding in and out
// one after another as 0xB7C10 has it)
void Dw3GuardRecordsPage(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t state = R32(0x54782C);
    if (!g_page || !state || !dw3::GuardChallenge() || !Memory()) return;
    const X86Context saved = ctx;
    uint8_t officer[4];
    const int players = dw3::ChallengeParty(officer), list = int(R32(0x5479FC)) - 3;
    // (the faces bigger the fewer they are; the name's place is 100 x 48)
    constexpr struct { int w, h, next; } kLook[3] = {{38, 42, 50}, {28, 31, 35}, {20, 22, 26}};
    const auto& look = kLook[std::clamp(players, 2, 4) - 2];
    for (int i = 0; i < kPlaces; i++) {
        const Run* r = Get(list, players, i);
        if (!r) continue;
        const int t = std::clamp(int(R32(0x547994)) - 2 * i, 0, 20) * 576 / 20, slide = state == 2 ? 0 : state == 1 ? 576 - t : -t;
        Faces(ctx, *r, i, i / 5 * 256 + 0x40 + 0x35 + slide, i % 5 * 56 + 0x68 + (48 - look.h) / 2, look.w, look.h, look.next, 0x64);
    }
    if (state == 2) {
        const uint32_t packet = g_mem + (R32(kBuffer) & 1) * kFrameMemory + 4 * kPlaces * kFaceSize;
        std::snprintf(static_cast<char*>(::kernel::HostPtr(g_text)), 16, "%d PLAYERS", players);
        // (between the round frame, whose inner edge is at 78 here, and the title's picture from 248 on)
        CallGuest(ctx, kDigits, {packet + 0x10, kLetters, 0x58, 0x3C, 0x64, 16, 24, g_text});
        Send(ctx, packet, kWordsSize);
    }
    ctx = saved;
}
