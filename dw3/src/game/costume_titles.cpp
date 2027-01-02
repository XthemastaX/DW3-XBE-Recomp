// The title of an officer's own scene (met, retreats, dies) names whom a costume mod puts in his place: "Shu General, Guan Yu"
// is "Shu General, Raiden Shogun" while the Guan Yu of the scene wears her. His rank stays; a title about his family ("Liu
// Bei's Brother", "Cao Pi's wife") goes, the name alone is left.
// Every title is drawn by 0x551A0, whoever wrote it: the map's text (line 8 * k + 7, a pack's too), a story scene's (0x603B0),
// XL's own (xl_victory.cpp) or a bare name (scene_motions.cpp). So the officer is found by the name in it: its last part, in
// French often its first; in the Japanese slot (日本語, 한국어, 中文) what follows its last wide space, as the slot's table has
// it. A title that is not like that stays as it is.
//
// A new costume mod: one line in kCostumes, with the officer whose place is taken, the mod's UnitName / NameActive (as
// jp_names.cpp uses them) and the name in each font's codes, each with one to use where the first has a letter the font
// lacks (nullptr: none, the title stays).
#include <cstdint>
#include <cstring>
#include <map>
#include <string>

#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

namespace dw3 {
uint32_t SlotPack();   // lang_korean.cpp: the Japanese slot's pack (1 Korean, 2-3 中文, 0 日本語)
uint32_t RaidenUnitName(uint32_t unit, uint32_t n);   // raiden.cpp ...: n, or another name's number if the unit wears the costume
uint32_t KafkaUnitName(uint32_t unit, uint32_t n);
uint32_t HuTaoUnitName(uint32_t unit, uint32_t n);
uint32_t ZiluanUnitName(uint32_t unit, uint32_t n);
uint32_t DongBaiUnitName(uint32_t unit, uint32_t n);
uint32_t GuinaifenUnitName(uint32_t unit, uint32_t n);
uint32_t LingQiUnitName(uint32_t unit, uint32_t n);
uint32_t RaidenNameNumber(uint32_t n);   // ... the same for a battle with one of him only
uint32_t KafkaNameNumber(uint32_t n);
uint32_t HuTaoNameNumber(uint32_t n);
uint32_t ZiluanNameNumber(uint32_t n);
uint32_t DongBaiNameNumber(uint32_t n);
uint32_t GuinaifenNameNumber(uint32_t n);
uint32_t LingQiNameNumber(uint32_t n);
}

namespace {
using ::kernel::G;
using ::kernel::R32;
using ::kernel::W32;

struct Costume {
    uint8_t officer;       // his class, which is his name's number
    const char* his;       // his name in the Latin titles
    uint32_t (*unit)(uint32_t, uint32_t);
    uint32_t (*battle)(uint32_t);
    const char* name;      // the costume's, Latin
    const char* slot[3][2];   // ... in Shift-JIS, the Korean pack's codes, the Chinese packs' codes
    const char* also = nullptr;   // his other name in a slot's titles (a pack's two texts differ)
};
constexpr Costume kCostumes[] = {
    {0, "Zhao Yun", dw3::HuTaoUnitName, dw3::HuTaoNameNumber, "Hu Tao",   // 胡桃, 호두, 胡桃
     {{"\x8C\xD3\x93\x8D", nullptr},
      {"\x8D\x74\x89\xBB", nullptr},
      {"\x8C\x7D\x8C\xF4", nullptr}}},
    {1, "Guan Yu", dw3::RaidenUnitName, dw3::RaidenNameNumber, "Raiden Shogun",   // 雷電将軍, 라이덴쇼군 / 장군, 雷電將軍 / 雷神
     {{"\x97\x8B\x93\x64\x8F\xAB\x8C\x52", nullptr},
      {"\x89\xE5\x8B\xEB\x90\xB0\x92\xF0\x88\xD6", "\x8C\x43\x88\xD6"},
      {"\x90\x74\x97\x47\x8D\xB8\x8C\x8C", "\x90\x74\x8D\x53"}}},
    {7, "Lu Xun", dw3::LingQiUnitName, dw3::LingQiNameNumber, "Lu Ling Qi",   // 呂玲綺 / りょれいき, 여령기, 呂玲綺
     {{"\x98\x43\x97\xE6\xE3\x59", "\x82\xE8\x82\xE5\x82\xEA\x82\xA2\x82\xAB"},
      {"\x8B\xB2\x8A\x49\x88\xE7", nullptr},
      {"\x8A\x4C\x95\xAF\x96\x4E", nullptr}}},
    {11, "Cao Cao", dw3::ZiluanUnitName, dw3::ZiluanNameNumber, "Ziluan",   // 子鸞 / しらん, 자란, 子鸞
     {{"\x8E\x71\xEA\x61", "\x82\xB5\x82\xE7\x82\xF1"},
      {"\x8B\xF8\x89\xE7", nullptr},
      {"\x88\xA9\x97\x6B", nullptr}}},
    {12, "Lu Bu", dw3::LingQiUnitName, dw3::LingQiNameNumber, "Lu Ling Qi",   // 呂玲綺 / りょれいき, 여령기, 呂玲綺
     {{"\x98\x43\x97\xE6\xE3\x59", "\x82\xE8\x82\xE5\x82\xEA\x82\xA2\x82\xAB"},
      {"\x8B\xB2\x8A\x49\x88\xE7", nullptr},
      {"\x8A\x4C\x95\xAF\x96\x4E", nullptr}}},
    {17, "Dong Zhuo", dw3::DongBaiUnitName, dw3::DongBaiNameNumber, "Dong Bai",   // 董白, 동백, 董白
     {{"\x93\x9F\x94\x92", nullptr},
      {"\x89\xB3\x8A\xB2", nullptr},
      {"\x8F\xFA\x89\x83", nullptr}}},
    {19, "Ma Chao", dw3::GuinaifenUnitName, dw3::GuinaifenNameNumber, "Guinaifen",   // 桂乃芬 / グイナイフェン, 계네빈, (中文: no 桂, no 芬)
     {{"\x8C\x6A\x94\x54\xE4\x8E", "\x83\x4F\x83\x43\x83\x69\x83\x43\x83\x74\x83\x46\x83\x93"},
      {"\x88\xC1\x89\x6F\x8A\xDA", nullptr},
      {nullptr, nullptr}}},
    {30, "Zhen Ji", dw3::KafkaUnitName, dw3::KafkaNameNumber, "Kafka",   // カフカ, 카프카, 卡芙卡
     {{"\x83\x4A\x83\x74\x83\x4A", nullptr},
      {"\x8C\xBE\x8D\x51\x8C\xBE", nullptr},
      {"\x89\x53\x8B\x9E\x89\x53", nullptr}}, "\x90\xB3\x94\x80"},   // (甄姬: 中文 PS2 has 甄宓 with ORIGINAL)
};
// the titles that go
constexpr const char* kFamily[] = {"wife", "Wife", "Brother", "'s Son ", "'s Son,", "Frau", "Bruder", "Sohn", "pouse de", "Fr\xAC""re de", "Fils de"};
constexpr const char* kFamilySlot[3][4] = {{"\x90\xB3\x8E\xBA", "\x95\x76\x90\x6C", "\x8B\x60\x92\xED", "\x92\x84\x8E\x71"},
                                          {"\x8C\x4F\x8B\x71", "\x8A\xD0\x8B\xED", "\x8B\xEA\x8D\x72\x8C\x51", "\x8C\x48\x8B\xF8"},
                                          {"\x89\x75\x8B\xDD", "\x88\xD6\x88\x8F", "\x8F\xEF\x8A\x6F", "\x94\x88\x88\xA9"}};   // wife, lady, sworn brother, heir
constexpr uint32_t kWideSpace[3] = {0x8140, 0x8840, 0x8140};
constexpr uint32_t kNamesSlot = 0x237968, kActors = 0x3C0990, kActorSize = 0x2A0, kGlyph = 0x7ED50;

bool Lead(uint8_t c) { return (c >= 0x80 && c <= 0x9F) || (c >= 0xE0 && c <= 0xFC); }   // (0x7F74A)

// the scene's one of him is in the costume: by the scene's first actor of it (30, +0x294 in use), as the mods' own quotes
bool Worn(const Costume& c) {
    for (uint32_t i = 0; i < 30; i++)
        if (const uint32_t a = kActors + kActorSize * i; G<uint8_t>(a + 0x294) && G<uint8_t>(a + 0x252) == c.officer)
            return c.unit(a, c.officer) != c.officer;
    return c.battle(c.officer) != c.officer;
}

// the font has every letter (the game's search gives 0 for one it lacks)
bool Drawn(X86Context& ctx, const char* s) {
    for (const uint8_t* p = reinterpret_cast<const uint8_t*>(s); *p; p += 2)
        if (!Lead(p[0]) || !p[1] || !::kernel::CallGuest(ctx, kGlyph, {uint32_t(p[0] << 8 | p[1])})) return false;
    return true;
}

bool Has(const std::string& s, const char* what, bool pairs) {
    const size_t n = std::strlen(what);
    for (size_t i = 0; i + n <= s.size(); i += pairs && Lead(uint8_t(s[i])) ? 2 : 1)
        if (!s.compare(i, n, what)) return true;
    return false;
}

// where his name is in a title, npos if it is not his
size_t LatinAt(const Costume& c, const std::string& title) {
    const std::string his = c.his;
    const size_t end = title.find_last_not_of(' ') + 1;   // (one of XL's ends with a space)
    const std::string before = end >= his.size() ? title.substr(0, end - his.size()) : "";
    const auto ends = [&](const char* w) { return before.size() >= std::strlen(w) && !before.compare(before.size() - std::strlen(w), std::string::npos, w); };
    if (end >= his.size() && !title.compare(end - his.size(), his.size(), his) && (before.empty() || ends(" ")) && !ends(" de "))   // ("Xiahou Dun, Officier de Cao Cao")
        return end - his.size();
    return !title.compare(0, his.size(), his) && title.size() > his.size() && title[his.size()] == ',' ? 0 : std::string::npos;
}
size_t SlotAt(const Costume& c, const std::string& title, uint32_t font) {
    size_t at = 0;
    for (size_t i = 0; i + 1 < title.size(); i += Lead(uint8_t(title[i])) ? 2 : 1)
        if (uint32_t(uint8_t(title[i]) << 8 | uint8_t(title[i + 1])) == kWideSpace[font]) at = i + 2;
    if (at >= title.size()) return std::string::npos;
    const uint32_t his = R32(kNamesSlot + 4 * c.officer);
    const bool same = his && !std::strncmp(title.c_str() + at, static_cast<const char*>(::kernel::HostPtr(his)), 32);
    return same || (font == 2 && c.also && !std::strcmp(title.c_str() + at, c.also)) ? at : std::string::npos;
}

// a title with the costume's name; empty: as it is
std::string Latin(const Costume& c, const std::string& title, size_t at) {
    for (const char* f : kFamily)
        if (Has(title, f, false)) return c.name;
    return title.substr(0, at) + c.name + title.substr(at + std::strlen(c.his));
}
std::string Slot(X86Context& ctx, const Costume& c, const std::string& title, size_t at, uint32_t font) {
    const char* name = nullptr;
    for (const char* s : c.slot[font])
        if (!name && s && Drawn(ctx, s)) name = s;
    if (!name) return {};
    for (const char* f : kFamilySlot[font])
        if (Has(title, f, true)) return name;
    return title.substr(0, at) + name;
}
}  // namespace

// [[hook]] at 0x551A0 (entry), a scene's title about to be drawn: [esp + 4]
void Dw3CostumeTitle(X86Context& ctx, uint8_t* base) {
    (void)base;
    const uint32_t text = R32(ctx.esp + 4);
    const char* s = text ? static_cast<const char*>(::kernel::HostPtr(text)) : nullptr;
    const void* nul = s ? std::memchr(s, 0, 256) : nullptr;
    if (!nul || nul == s) return;
    const std::string title(s, static_cast<const char*>(nul));
    const bool slot = R32(0x2469D0) == 1;
    const uint32_t font = !slot || !dw3::SlotPack() ? 0 : dw3::SlotPack() == 1 ? 1 : 2;
    const Costume* c = nullptr;
    size_t at = std::string::npos;
    for (const Costume& k : kCostumes)
        if (at == std::string::npos && (at = slot ? SlotAt(k, title, font) : LatinAt(k, title)) != std::string::npos) c = &k;
    if (!c || !Worn(*c)) return;
    std::string now;
    if (slot) {
        const X86Context saved = ctx;
        now = Slot(ctx, *c, title, at, font);
        ctx = saved;
    } else {
        now = Latin(*c, title, at);
    }
    if (now.empty() || now == title) return;
    static std::map<std::string, uint32_t> made;   // (a few dozen at most)
    uint32_t& guest = made[now];
    if (!guest) {
        guest = ::mem::AllocSystem(uint32_t(now.size() + 16) & ~15u, 16);
        if (!guest) return;
        std::memcpy(::kernel::HostPtr(guest), now.c_str(), now.size() + 1);
        LOGI("costume titles: %s in place of %s%s%s", c->name, c->his, slot ? "" : ": ", slot ? "" : now.c_str());
    }
    W32(ctx.esp + 4, guest);
}
