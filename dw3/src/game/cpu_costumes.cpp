// CPU officers' costumes (Mods window, F2): the look each of the 41 playable officers wears when the CPU plays them.
// - The choices: the game's own, the alternate colour, the Dynasty Tactics outfit (Lu Bu, Sun Shang Xiang) and the
//   add-on packs' costumes (Nu Wa WO2, Lu Bu DW2, Cao Cao Ziluan, Zhao Yun Hu Tao). Saved in settings.toml's
//   [cpu_costumes], only the ones that are not the game's own. Taken at a battle's set-up (0x6E410), so a change counts
//   from the next battle.
// - A battle loads one model per character type (0x44670, slots 0x3AF770), and the costumes' files are swapped per type
//   (src/game/xl_costume_select.cpp, Dw3XlTacticsBattleFaces). When no player plays the officer, that alone does it: no
//   more models than the game loads. The alternate colour: the model row's texture (+8 / +A) is the alternate (+0x1C).
// - A player's own officer takes over the stage's record of that officer on the player's side (0x41710), so a CPU copy is
//   there only when the other side has one too. The game gives it the colour the player doesn't wear (0x136FB); a
//   costume for one of the two goes into a second model slot (the costume mirror, src/game/wo2_nuwa.cpp): the CPU's
//   copies' when they wear it and the player doesn't, the player's when the CPU's shall wear the alternate colour (that
//   one only once the roster is known to have such a copy: Dw3CpuCostumeRoster). There is one such slot a battle.
// - The menu wins over a costume a player or a Warrior bodyguard wears (default: the officer's own outfit): the CPU's
//   copy gets a look of its own through that slot, once the roster is known (CpuBeside, src/game/xl_costume_select.cpp).
//   Two looks of one officer at most: a third falls back to the files of the type. Left to the game: Lu Bu in the
//   Tactics Lu Bu's battles.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include <imgui.h>
#include <toml++/toml.hpp>

#include "app/app.h"
#include "common/search_box.h"
#include "common/settings_ui.h"
#include "core/log.h"
#include "game/cpu_costumes.h"
#include "game/xl_bodyguards.h"
#include "kernel/kernel.h"
#include "xdk/hle.h"

namespace dw3 {
bool JoinHolds(uint32_t p);   // guard_join.cpp: player p's Warrior was picked by who plays it
bool ChallengeMate(uint32_t p);   // guard_challenge.cpp: the same in a challenge
bool GuardTeams();   // guard_versus.cpp: the same in Versus Mode
bool XlTacticsInstalled(int k);   // src/game/xl_costume.cpp
bool& Wo2NuWaOn();
bool& Dw2LuBuOn();
bool& ZiluanOn();
bool& HuTaoOn();
bool HuTaoAltInstalled();
bool Wo2NuWaSecondInstalled();
bool& KafkaOn();
bool& RaidenOn();
bool& LingQiOn(int host);
bool LingQiInstalled(int host);   // src/game/lingqi.cpp: host 0 Lu Bu, 1 Lu Xun
bool& DongBaiOn();   // src/game/dongbai.cpp
bool DongBaiInstalled(int look);
bool& GuinaifenOn();   // src/game/guinaifen.cpp
bool GuinaifenInstalled();
extern bool g_tactics_enemy;   // src/game/xl_costume_select.cpp: this battle's enemy is the Tactics Lu Bu

namespace {
using ::kernel::G;
using ::kernel::R32;

constexpr int kOfficers = 41;
// +0x54 its record's number, +0x58 character, +0x5C its side, +0x64 present, +0x74 / +0x75 Warrior bodyguard, +0x76 costume
constexpr uint32_t kPlayers = 0x4117B8, kPlayerSize = 0x78;
constexpr uint32_t kRoster = 0x394738, kSideSize = 0x1FE0, kRecords = 0xFF, kRecordSize = 0x20;   // +0xA officer, +0x10 in use
constexpr uint32_t kActors = 0x3C0990, kActorsEnd = kActors + 0x1E * 0x2A0;   // the cutscenes' units (0x5EED0)

struct Officer {
    const char *name, *key;
};
const Officer kNames[kOfficers] = {
    {"Zhao Yun", "zhao_yun"},       {"Guan Yu", "guan_yu"},         {"Zhang Fei", "zhang_fei"},
    {"Xiahou Dun", "xiahou_dun"},   {"Dian Wei", "dian_wei"},       {"Xu Zhu", "xu_zhu"},
    {"Zhou Yu", "zhou_yu"},         {"Lu Xun", "lu_xun"},           {"Taishi Ci", "taishi_ci"},
    {"Diao Chan", "diao_chan"},     {"Zhuge Liang", "zhuge_liang"}, {"Cao Cao", "cao_cao"},
    {"Lu Bu", "lu_bu"},             {"Sun Shang Xiang", "sun_shang_xiang"}, {"Liu Bei", "liu_bei"},
    {"Sun Jian", "sun_jian"},       {"Sun Quan", "sun_quan"},       {"Dong Zhuo", "dong_zhuo"},
    {"Yuan Shao", "yuan_shao"},     {"Ma Chao", "ma_chao"},         {"Huang Zhong", "huang_zhong"},
    {"Xiahou Yuan", "xiahou_yuan"}, {"Zhang Liao", "zhang_liao"},   {"Sima Yi", "sima_yi"},
    {"Lu Meng", "lu_meng"},         {"Gan Ning", "gan_ning"},       {"Jiang Wei", "jiang_wei"},
    {"Zhang Jiao", "zhang_jiao"},   {"Xu Huang", "xu_huang"},       {"Zhang He", "zhang_he"},
    {"Zhen Ji", "zhen_ji"},         {"Huang Gai", "huang_gai"},     {"Sun Ce", "sun_ce"},
    {"Wei Yan", "wei_yan"},         {"Pang Tong", "pang_tong"},     {"Meng Huo", "meng_huo"},
    {"Zhu Rong", "zhu_rong"},       {"Da Qiao", "da_qiao"},         {"Xiao Qiao", "xiao_qiao"},
    {"Fu Xi", "fu_xi"},             {"Nu Wa", "nu_wa"}};
struct Kingdom {
    const char* name;
    int officers[12], count;
};
constexpr Kingdom kKingdoms[] = {{"Shu", {14, 1, 2, 0, 19, 20, 10, 26, 33, 34}, 10},
                                 {"Wei", {11, 3, 21, 4, 5, 22, 28, 29, 23, 30}, 10},
                                 {"Wu", {15, 32, 16, 13, 6, 7, 8, 24, 25, 31, 37, 38}, 12},
                                 {"Others", {12, 9, 17, 18, 27, 35, 36, 39, 40}, 9}};
const char* const kLookKeys[kCpuLooks] = {"default", "alternate", "tactics", "model", "model2"};

uint8_t g_look[kOfficers] = {};   // the menu's
uint8_t g_now[kOfficers] = {};    // this battle's
uint8_t g_guard[kOfficers] = {};  // the same for a Warrior bodyguard (CpuLookDrop is about the CPU's copies only)
uint16_t g_alt_orig[kOfficers][2] = {};   // the rows' own textures while the alternate is in (0: not)
bool g_open = false;
bool g_on = true;   // settings.toml cpu_costumes_on
bool g_moves = true;   // settings.toml cpu_costumes_moves
bool g_moves_now = true;   // this battle's

const char* ModelName(int c) {
    return c == 0    ? "Hu Tao (Genshin Impact)"
           : c == 1  ? "Raiden Shogun (Genshin Impact)"
           : c == 11 ? "Ziluan (DW3 Remastered)"
           : c == 30 ? "Kafka (Zenless Zone Zero x Honkai: Star Rail)"
           : c == 17 ? "Dong Bai (Dynasty Warriors 9)"
           : c == 19 ? "Guinaifen (Honkai: Star Rail)"
           : c == 7  ? "Lu Ling Qi (Dynasty Tactics 2)"
           : c == 12 ? "Dynasty Warriors 2"
           : c == 40 ? "Warriors Orochi 2"
                     : nullptr;
}
bool Offers(int c, int look) {   // the officer has such a look at all
    return look == kCpuTactics ? c == 12 || c == 13 : look == kCpuModel ? ModelName(c) != nullptr : look == kCpuModel2 ? c == 0 || c == 12 || c == 17 || c == 40 : true;
}
// why a look can't be worn now, or null
const char* Missing(int c, int look) {
    if (look == kCpuTactics) return XlTacticsInstalled(c - 12) ? nullptr : "Xtreme Legends files not installed";
    if (!CpuIsModel(look)) return nullptr;
    const bool in = c == 19 ? GuinaifenInstalled() : c == 7 ? LingQiInstalled(1) : c == 17 ? DongBaiInstalled(look == kCpuModel2) : look == kCpuModel2 ? (c == 12 ? LingQiInstalled(0) : c == 40 ? Wo2NuWaSecondInstalled() : HuTaoAltInstalled()) : c == 0 ? HuTaoInstalled() : c == 1 ? RaidenInstalled() : c == 11 ? ZiluanInstalled() : c == 12 ? Dw2LuBuInstalled() : c == 30 ? KafkaInstalled() : Wo2NuWaInstalled();
    if (!in) return "pack not installed";
    const bool on = c == 19 ? GuinaifenOn() : c == 7 ? LingQiOn(1) : c == 17 ? DongBaiOn() : c == 0 ? HuTaoOn() : c == 1 ? RaidenOn() : c == 11 ? ZiluanOn() : c == 12 ? (look == kCpuModel2 ? LingQiOn(0) : Dw2LuBuOn()) : c == 30 ? KafkaOn() : Wo2NuWaOn();
    return on ? nullptr : "switched off in Character models";
}
std::string LookName(int c, int look) {
    if (look == kCpuAlternate) return "Alternate colour";
    if (look == kCpuTactics) return "Dynasty Tactics outfit";
    if (look == kCpuModel) return ModelName(c);
    if (look == kCpuModel2) return c == 12 ? "Lu Ling Qi (Dynasty Tactics 2)" : c == 17 ? "Dong Bai, plaid dress" : c == 40 ? "Warriors Orochi 2, second colour" : "Hu Tao, Cherries Snow-Laden";
    return "Default";
}
uint32_t Row(uint32_t c) { return 0x21B140 + 0x120 * c; }
// player p's Warrior bodyguard was picked on a character select, by who plays it (players 3 and 4): always worn as picked
bool WarriorPicked(uint32_t p) { return GuardTeams() || JoinHolds(p) || ChallengeMate(p); }
// one of them wears officer c's pack costume
bool PickedModel(uint32_t c) {
    for (uint32_t p = 0; p < 2; p++) {
        const uint32_t pl = kPlayers + kPlayerSize * p;
        if (G<uint8_t>(pl + 0x64) && G<uint8_t>(pl + 0x74) == 1 && G<uint8_t>(pl + 0x75) == c && WarriorPicked(p) && !(c == 12 && g_tactics_enemy) &&
            (c == 12 ? G<uint8_t>(pl + 0x77) == 3 : G<uint8_t>(pl + 0x77) >= 2))   // (Lu Bu's 2 and 4 have no moves of their own)
            return true;
    }
    return false;
}
}  // namespace

bool& CpuCostumesOn() { return g_on; }
bool& CpuCostumeMovesOn() { return g_moves; }

void CpuCostumesSettingsLoad(const void* table) {
    const toml::table* t = (*static_cast<const toml::table*>(table))["cpu_costumes"].as_table();
    if (!t) return;
    for (int c = 0; c < kOfficers; c++) {
        const std::string v = (*t)[kNames[c].key].value_or(std::string());
        for (int l = 1; l < kCpuLooks; l++)
            if (v == kLookKeys[l] && Offers(c, l)) g_look[c] = uint8_t(l);
    }
}
void CpuCostumesSettingsSave(void* table) {
    toml::table mine;
    for (int c = 0; c < kOfficers; c++)
        if (g_look[c]) mine.insert_or_assign(kNames[c].key, std::string(kLookKeys[g_look[c]]));
    // written when empty too: app::Save keeps the file's tables that are not given, a reset would come back
    static_cast<toml::table*>(table)->insert_or_assign("cpu_costumes", std::move(mine));
}

// a battle's set-up: the menu's choices that can be worn, for the whole battle
void CpuCostumesStart() {
    CpuCostumesEnd();   // a battle left without its end (soft reset)
    g_moves_now = g_moves;
    for (int c = 0; c < kOfficers; c++) {
        const int l = g_on ? g_look[c] : 0;
        g_now[c] = g_guard[c] = uint8_t(l && !Missing(c, l) ? l : 0);
    }
}
void CpuCostumesEnd() {
    for (uint32_t c = 0; c < kOfficers; c++) {
        CpuCostumeAlternate(c, false);
        g_now[c] = g_guard[c] = 0;
    }
}
int CpuLook(uint32_t c) { return c < kOfficers ? g_now[c] : 0; }
bool CpuModelMoves(uint32_t c, bool player_wears, bool players_setting) {
    if (player_wears || !CpuIsModel(CpuLook(c)) || PickedModel(c)) return players_setting;
    LOGI("cpu costumes: %s in the costume, %s", kNames[c].name, g_moves_now ? "its own moves" : "the DW3 moves");
    return g_moves_now;
}
int CpuModelWeapon(uint32_t c, uint32_t unit) {
    if (!CpuIsModel(CpuLook(c))) return -1;
    if (unit && !(unit >= kActors && unit < kActorsEnd)) return CpuOfficerUnit(unit) ? int(g_moves_now) : -1;
    for (uint32_t p = 0; p < 2; p++) {
        const uint32_t pl = kPlayers + kPlayerSize * p;
        if (G<uint8_t>(pl + 0x64) && R32(pl + 0x58) == c) return -1;   // may be the player's
    }
    return int(g_moves_now);
}
void CpuLookDrop(uint32_t c, const char* why) {
    if (!CpuLook(c)) return;
    LOGI("cpu costumes: %s keeps the game's look: %s", kNames[c].name, why);
    g_now[c] = 0;
}

// the officer's model row with its alternate texture as the normal one (on), or its own back
void CpuCostumeAlternate(uint32_t c, bool on) {
    if (c >= kOfficers || on == (g_alt_orig[c][0] != 0)) return;
    uint16_t &t1 = G<uint16_t>(Row(c) + 8), &t2 = G<uint16_t>(Row(c) + 0xA);
    if (on) {
        const uint16_t alt = G<uint16_t>(Row(c) + 0x1C);
        if (!alt || alt >= 0x7D6) return;   // 0x7D6: none
        g_alt_orig[c][0] = t1, g_alt_orig[c][1] = t2;
        t1 = t2 = alt;
    } else {
        t1 = g_alt_orig[c][0], t2 = g_alt_orig[c][1];
        g_alt_orig[c][0] = g_alt_orig[c][1] = 0;
    }
}

// a present player's Warrior bodyguard in this battle. The player's fields also hold the one saved with the character: with
// XL's bodyguards that one isn't in the battle unless WARRIOR BODYGUARD was picked (as XlTacticsLuBuEnemy)
bool CpuCostumeWarrior(uint32_t c) {
    if (xlbg::System() && !xlbg::WarriorMode()) return false;
    for (uint32_t p = 0; p < 2; p++) {
        const uint32_t pl = kPlayers + kPlayerSize * p;
        if (G<uint8_t>(pl + 0x64) && G<uint8_t>(pl + 0x74) == 1 && G<uint8_t>(pl + 0x75) == c) return true;
    }
    return false;
}

// The Xbox's own Bodyguards page knows a Warrior bodyguard's two colours only (+0x77, saved with the character: record
// +0x22), so with the Xbox's bodyguards a special costume chosen for the officer in the Mods window is the guard's too,
// whichever colour the page has (the user, 25 Dec 2026). XL's pick has every costume, and so has a
// character select (WarriorPicked; X, 31 Dec 2026): always as picked. The player's field stays the game's: it is saved after the battle
uint8_t WarriorCostume(uint32_t p) {
    const uint32_t pl = kPlayers + kPlayerSize * p, c = G<uint8_t>(pl + 0x75);
    const uint8_t picked = G<uint8_t>(pl + 0x77);
    if (xlbg::System() || WarriorPicked(p) || c >= kOfficers || (c == 12 && g_tactics_enemy)) return picked;
    const int l = g_guard[c];
    return l == kCpuTactics ? 2 : l == kCpuModel ? (c == 12 ? 3 : 2) : l == kCpuModel2 ? (c == 12 ? 4 : 3) : picked;
}

// the loaded stage's roster has the officer for the CPU: in use and not a player's own record
bool CpuOfficerInRoster(uint32_t c) {
    for (uint32_t side = 0; side < 2; side++)
        for (uint32_t i = 0; i < kRecords; i++) {
            const uint32_t r = kRoster + kSideSize * side + kRecordSize * i;
            if (!G<uint8_t>(r + 0x10) || G<uint16_t>(r + 0xA) != c) continue;
            bool player = false;
            for (uint32_t p = 0; p < 2; p++) {
                const uint32_t pl = kPlayers + kPlayerSize * p;
                player |= G<uint8_t>(pl + 0x64) && R32(pl + 0x5C) == side && R32(pl + 0x54) == i;
            }
            if (!player) return true;
        }
    return false;
}

// a battle unit of the CPU's: not a player's bodyguard (+0x242 class 1), not a cutscene's actor. Whether it is a
// player's own unit is for the caller
bool CpuOfficerUnit(uint32_t unit) {
    return unit && !(unit >= kActors && unit < kActorsEnd) && G<uint8_t>(unit + 0x242) > 1;
}

// (the roster's records can't tell any more: a met or fallen officer's isn't "in use" by then)
bool CpuSceneOfficer(uint32_t c) {
    if (!g_on || (!CpuLook(c) && CostumeMirrorType() != c)) return false;
    const uint8_t kind = G<uint8_t>(0x3C08F0);
    bool cpu = false;
    for (uint32_t p = 0; p < 2 && kind <= 2; p++) {
        const uint32_t pl = kPlayers + kPlayerSize * p, unit = CostumePlayerUnit(p);
        if (!G<uint8_t>(pl + 0x64) || R32(pl + 0x58) != c) continue;
        cpu = !(kind && unit && G<int16_t>(unit + 0x22C) <= 0);   // not a player's own defeat
        break;
    }
    static int logs = 0;
    if (logs++ < 16) LOGI("cpu costumes: scene kind %u, officer %u: %s", kind, c, cpu ? "the CPU's copy" : "not the CPU's copy");
    return cpu;
}

bool CpuCostumesOpen() { return g_open; }
void CpuCostumesShow(bool open) { g_open = open; }

void CpuCostumesButton() {
    int n = 0;
    for (uint8_t l : g_look) n += l != 0;
    if (ImGui::Button("CPU officers' costumes...")) g_open = true;
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Opens a list of the 41 playable officers, to pick the look each one wears when the CPU plays\n"
                          "them: the alternate colour, a Dynasty Tactics outfit or an installed model costume.\n"
                          "Takes effect from the next battle.");
    ImGui::SameLine();
    if (!g_on) ImGui::TextDisabled("(off)");
    else if (n) ImGui::TextDisabled("(%d changed)", n);
    else ImGui::TextDisabled("(all default)");
}

// the menu, in the Mods window's place while it is open
void CpuCostumesUi() {
    ImGuiIO& io = ImGui::GetIO();
    io.FontGlobalScale = std::max(1.0f, io.DisplaySize.y / 900.0f);
    const float em = ImGui::GetFontSize();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(std::min(em * 40, io.DisplaySize.x * 0.95f), io.DisplaySize.y * 0.88f), ImGuiCond_Always);
    bool save = false, open = true;
    if (ImGui::Begin("CPU officers' costumes", &open,
                     ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::TextUnformatted("What each officer wears when the CPU plays them, ally or enemy.");
        ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "Changes take effect from the next battle.");
        if (ImGui::Checkbox("Use these costumes", &g_on)) save = true;
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Off: every CPU officer looks as the game has them. Your choices below are kept.");
        ImGui::SameLine(0, em * 2);
        if (ImGui::Button("Reset all to Default")) {
            std::fill(std::begin(g_look), std::end(g_look), uint8_t(0));
            save = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("Back to Mods")) open = false;
        ImGui::BeginDisabled(!g_on);
        if (ImGui::Checkbox("Use the moveset and weapon that come with a model swap", &g_moves)) save = true;
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("On: CPU officers in these costumes fight with the costume's own moves and weapon:\n"
                              "- Nu Wa, Warriors Orochi 2: the Dynasty Warriors 5 Rapier moves\n"
                              "- Lu Bu, Dynasty Warriors 2: his DW2 moves\n"
                              "- Zhao Yun, Hu Tao: her moves and the Staff of Homa, whatever spear he has\n"
                              "Off: they keep their Dynasty Warriors 3 moves and weapons. The other costumes have neither.\n"
                              "Your own moves and weapons follow the switches in Character models. If you wear the same costume as the\n"
                              "CPU's copy, it moves as you do. A CPU DW2 Lu Bu against your Lu Bu in another outfit keeps\n"
                              "DW3's moves.");
        ImGui::TextDisabled("These win over the costume you pick for yourself. Special cases: hover here.");
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("If the CPU has the officer you play, or your Warrior bodyguard, too: the CPU's copy wears the look\n"
                              "chosen here (Default: the officer's own outfit), you and the bodyguard what you picked.\n"
                              "The base game's Bodyguards page has no special costumes to pick: with those bodyguards, a\n"
                              "Tactics outfit or model costume chosen here is your Warrior bodyguard's too.\n"
                              "The game can hold two outfits of one officer in a battle, and that for one officer only:\n"
                              "- you, the bodyguard and the CPU's copy all in different outfits: the CPU's copy wears yours,\n"
                              "- two officers that need it: the first one's only (yours before the bodyguard's).\n"
                              "The battle against the Tactics Lu Bu keeps its Lu Bu.");
        static char typed[48] = "";
        if (ImGui::IsWindowAppearing()) typed[0] = 0;
        SearchBox("##search", "Search officers and costumes", typed, em * 20);
        auto fits = [&](const Kingdom& k, int c) {   // by the officer, the kingdom or a costume there is for them
            std::string all = std::string(kNames[c].name) + " " + k.name;
            for (int l = 1; l < kCpuLooks; l++)
                if (l != kCpuAlternate && Offers(c, l)) all += std::string(" ") + LookName(c, l);
            return SearchHas(all, typed);
        };
        bool found = false;
        ImGui::BeginDisabled(!g_on);
        if (ImGui::BeginTable("##cpu_officers", 2,
                              ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
            ImGui::TableSetupColumn("Officer", ImGuiTableColumnFlags_WidthFixed, em * 11);
            ImGui::TableSetupColumn("Look", ImGuiTableColumnFlags_WidthStretch);
            for (const Kingdom& k : kKingdoms) {
                if (std::none_of(k.officers, k.officers + k.count, [&](int c) { return fits(k, c); })) continue;
                found = true;
                ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(k.name);
                for (int i = 0; i < k.count; i++) {
                    const int c = k.officers[i];
                    if (!fits(k, c)) continue;
                    ImGui::PushID(c);
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::AlignTextToFramePadding();
                    if (g_look[c]) ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.4f, 1.0f), "%s", kNames[c].name);
                    else ImGui::TextUnformatted(kNames[c].name);
                    ImGui::TableNextColumn();
                    auto label = [&](int l) {
                        std::string s = LookName(c, l);
                        if (const char* why = Missing(c, l)) s += std::string(" (") + why + ")";
                        return s;
                    };
                    ImGui::SetNextItemWidth(-1);
                    if (ImGui::BeginCombo("##look", label(g_look[c]).c_str())) {
                        for (int l = 0; l < kCpuLooks; l++) {
                            if (!Offers(c, l)) continue;
                            if (ImGui::Selectable(label(l).c_str(), l == g_look[c],
                                                  Missing(c, l) ? ImGuiSelectableFlags_Disabled : 0)) {
                                g_look[c] = uint8_t(l);
                                save = true;
                            }
                            if (l == g_look[c]) ImGui::SetItemDefaultFocus();
                        }
                        ImGui::EndCombo();
                    }
                    ImGui::PopID();
                }
            }
            if (!found) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextDisabled("Nothing found.");
            }
            ImGui::EndTable();
        }
        ImGui::EndDisabled();
    }
    ImGui::End();
    if (save) app::Save();
    if (!open) g_open = false;
}

}  // namespace dw3

// [[hook]] at 0x13763, a unit's set-up past its colour (esi; +0x252 type, +0x253 colour: 0 its own, p + 1 player p's
// alternate texture, loaded for every present player): a CPU copy of a player's officer that shall wear the alternate
// colour takes that player's copy of it (the game does so itself when the player wears the normal one)
void Dw3CpuCostumeUnit(X86Context& ctx, uint8_t* base) {
    (void)base;
    using namespace dw3;
    const uint32_t unit = ctx.esi, c = G<uint8_t>(unit + 0x252);
    if (c == 40) {   // Nu Wa in her WO2 costume: the sheet with the colours picked for this one
        const uint8_t cls = G<uint8_t>(unit + 0x242);
        int player = -1;
        for (int p = 0; p < 2 && cls == 0; p++)
            if (unit == CostumePlayerUnit(uint32_t(p))) player = p;
        const int colour = cls == 0 && player < 0 ? -1 : Wo2NuWaColour(player, cls == 1);
        if (colour >= 0) {
            G<uint8_t>(unit + 0x253) = uint8_t(colour);
            LOGI("wo2 nu wa: unit %08X (class %u, player %d) in texture slot %d", unit, cls, player + 1, colour);
            return;
        }
    }
    // a Warrior bodyguard of an officer a player plays (the mod, src/game/xl_warrior.cpp): the colour picked for him, as
    // 0x132C2 gave it. The game has just changed it to the one the player doesn't wear (0x1371A)
    if (G<uint8_t>(unit + 0x242) == 1 && CpuCostumeWarrior(c))
        for (uint32_t p = 0; p < 2; p++) {
            const uint32_t pl = kPlayers + kPlayerSize * p;
            if (!G<uint8_t>(pl + 0x64) || G<uint8_t>(pl + 0x74) != 1 || G<uint8_t>(pl + 0x75) != c) continue;
            const uint8_t picked = WarriorCostume(p);
            G<uint8_t>(unit + 0x253) = picked == 1 ? uint8_t(p + 3) : uint8_t(0);
            LOGI("xl warrior: bodyguard unit %08X is %s in costume %u (picked %u), colour %u", unit, kNames[c].name, picked,
                 G<uint8_t>(pl + 0x77), G<uint8_t>(unit + 0x253));
            return;
        }
    if (!CpuLook(c) || !CpuOfficerUnit(unit)) return;
    if (CpuLook(c) == kCpuAlternate)
        for (uint32_t p = 0; p < 2; p++) {
            const uint32_t pl = kPlayers + kPlayerSize * p;
            if (!G<uint8_t>(pl + 0x64) || R32(pl + 0x58) != c) continue;
            // a player's special costume without a model slot of its own: its files are every copy's
            if (G<uint8_t>(pl + 0x76) >= 2 && CostumeMirrorType() != c) break;
            G<uint8_t>(unit + 0x253) = uint8_t(p + 1);
            break;
        }
    LOGI("cpu costumes: unit %08X (side %u, class %u) is %s in %s, colour %u", unit, G<uint8_t>(unit + 0x244),
         G<uint8_t>(unit + 0x242), kNames[c].name, LookName(int(c), CpuLook(c)).c_str(), G<uint8_t>(unit + 0x253));
}
