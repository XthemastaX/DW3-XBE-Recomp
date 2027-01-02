// PC settings screen (from KK2002's): F1, or Back + left stick click on a controller, opens it over the game. Every change is applied
// at once and saved to settings.toml beside the exe. While it is open the game gets no controller input.
// The Mods screen (F2, Back + right stick click, or its button here) holds the ported gameplay mods (src/game/mods.cpp).
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include <imgui.h>
#include <toml++/toml.hpp>

#include "app/app.h"
#include "common/search_box.h"
#include "core/input.h"
#include "core/log.h"
#include "game/battle_music.h"
#include "game/cpu_costumes.h"
#include "game/code_mods.h"
#include "game/data_mods.h"
#include "gpu/backend.h"
#include "gpu/simple_dirty.h"
#include "settings_ui.h"
#include "game/menu_mouse.h"

namespace dw3 {

namespace {

std::atomic<bool> g_open{false}, g_mods_open{false};
std::atomic<bool> g_fps_key{false};  // F4 pressed: turned over by the next picture (FpsUi)
bool g_keys_open = false;  // the keyboard and mouse window, beside the settings
bool g_combo_held = false, g_mods_combo_held = false;

constexpr uint16_t kStart = 0x10, kBack = 0x20, kLeftThumb = 0x40, kRightThumb = 0x80;  // input::Pad::buttons, XINPUT order

// soft reset, as the PS2 versions' Select + Start: Back + Start held half a second (also with LT + RT, the Xbox habit;
// the Xbox port has no reset of its own). src/game/soft_reset.cpp does it: out of a battle as its Quit does, else a
// restart.
bool g_soft_reset = true;
struct ResetHold {
    bool held = false, fired = false;
    std::chrono::steady_clock::time_point since;
};
ResetHold g_reset_hold[4];

struct Res {
    uint32_t w, h;
};

// the monitor's modes, widest first, without repeats; 0x0 stands for the desktop
std::vector<Res> Modes() {
    std::vector<Res> out{{0, 0}};
    DEVMODEW dm{};
    dm.dmSize = sizeof(dm);
    for (DWORD i = 0; EnumDisplaySettingsW(nullptr, i, &dm); i++) {
        if (dm.dmPelsWidth < 640 || dm.dmPelsHeight < 480 || dm.dmBitsPerPel < 32) continue;
        Res r{dm.dmPelsWidth, dm.dmPelsHeight};
        if (std::none_of(out.begin(), out.end(), [&](const Res& o) { return o.w == r.w && o.h == r.h; })) out.push_back(r);
    }
    std::sort(out.begin() + 1, out.end(), [](const Res& a, const Res& b) { return a.w != b.w ? a.w > b.w : a.h > b.h; });
    return out;
}

std::string ResName(const Res& r) {
    char s[64];
    if (!r.w) {
        app::Mode d = app::Desktop();
        std::snprintf(s, sizeof(s), "Desktop (%ux%u)", d.width, d.height);
    } else {
        std::snprintf(s, sizeof(s), "%ux%u", r.w, r.h);
    }
    return s;
}

}  // namespace

bool SettingsOpen() { return g_open || g_mods_open; }

bool& SoftReset() { return g_soft_reset; }

bool& HighRefresh() {
    static bool on = false;
    return on;
}
void HighRefreshApply() { gpu::g_smooth = HighRefresh() ? 2 : 0; }

bool& ShowFps() {
    static bool on = false;
    return on;
}

void SettingsToggle() { g_open = !g_open; }

// first run, no settings file yet: the defaults written out, so the file is there to edit
void SettingsInit() {
    InstallWidescreen();  // the renderer extension, before the renderer is made (widescreen.cpp)
    gpu::g_smooth_ready = true;
    gpu::g_join_draws = true;  // models are drawn as many short strips
    gpu::g_keep_shaders = true;
    HighRefreshApply();
    gpu::g_vsc_tracked = true;  // DW3 writes its vertex constants only through the Direct3D layer (render thread)
    input::MouseAimWanted(MouseBowAim());  // the mouse held for the bow from the first battle (src/game/bow_aim.cpp)
    if (!std::filesystem::exists(app::ExeDir() / app::kGame.settings)) app::Save();
}

bool SettingsMessage(void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result) {
    (void)hwnd;
    if (msg == WM_KEYDOWN && wp == VK_F1) {
        SettingsToggle();
        *result = 0;
        return true;
    }
    if (msg == WM_KEYDOWN && wp == VK_F2) {
        g_mods_open = !g_mods_open;
        *result = 0;
        return true;
    }
    if (msg == WM_KEYDOWN && wp == VK_F4) {
        if (!(lp & (1 << 30))) g_fps_key = true;   // (not the repeats of a held key)
        *result = 0;
        return true;
    }
    return false;
}

void SettingsPad(int port, input::Pad& pad) {
    input::PadsAfterKeyboard(GuardPlayers() && KeyboardAlone());
    SoftResetCombo(port, (pad.buttons & (kBack | kStart)) == (kBack | kStart));
    if (SoftResetPad(port, pad)) {  // the soft reset holds the controllers: no new reset until all is let go
        g_reset_hold[size_t(port) & 3] = ResetHold{};
        return;
    }
    bool reset = g_soft_reset && !g_open && !g_mods_open && (pad.buttons & (kBack | kStart)) == (kBack | kStart);
    ResetHold& h = g_reset_hold[size_t(port) & 3];
    if (!reset) {
        h.held = h.fired = false;
    } else if (!h.held) {
        h.held = true;
        h.since = std::chrono::steady_clock::now();
    } else if (!h.fired && std::chrono::steady_clock::now() - h.since >= std::chrono::milliseconds(500)) {
        h.fired = true;  // once a hold
        LOGI("soft reset (Back + Start on controller %d)", port + 1);
        SoftResetRequest();
    }
    bool combo = (pad.buttons & (kBack | kLeftThumb)) == (kBack | kLeftThumb);
    if (combo && !g_combo_held) SettingsToggle();
    g_combo_held = combo;
    bool mods_combo = (pad.buttons & (kBack | kRightThumb)) == (kBack | kRightThumb);
    if (mods_combo && !g_mods_combo_held) g_mods_open = !g_mods_open;
    g_mods_combo_held = mods_combo;
    if (g_open || g_mods_open) pad = input::Pad{.connected = pad.connected};  // the game sees an idle controller
}

// the Mods screen: one checkbox per ported mod, its author and what it does
void ModsUi() {
    if (!g_mods_open) {
        BattleMusicShow(false);
        return CpuCostumesShow(false);
    }
    if (CpuCostumesOpen()) {   // its own menu, in this window's place
        CpuCostumesUi();
        return;
    }
    if (BattleMusicOpen()) {   // src/game/battle_music.cpp, the same way
        BattleMusicUi();
        return;
    }
    ImGuiIO& io = ImGui::GetIO();
    io.FontGlobalScale = std::max(1.0f, io.DisplaySize.y / 900.0f);
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    bool open = true;
    static char typed[48] = "";   // the Mods page's search
    static ImVec2 whole;           // ... and the window as it is without one: it stays as large while there is one
    if (typed[0]) ImGui::SetNextWindowSizeConstraints(whole, ImVec2(FLT_MAX, FLT_MAX));
    if (!ImGui::Begin("Dynasty Warriors 3 - Mods", &open,
                      ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::End();
        return;
    }
    if (ImGui::IsWindowAppearing()) typed[0] = 0;
    bool save = false;
    // two tabs: the gameplay mods, and the character model add-ons (group "Character models") on their own page
    auto model = [](const Mod& m) { return !std::strcmp(m.group, "Character models"); };
    if (!ImGui::BeginTabBar("##modtabs")) {
        ImGui::End();
        return;
    }
    auto models_tab = [&] {   // the second tab, after "Mods"
        if (!ImGui::BeginTabItem("Character models")) return;
        bool any_model = false;
        for (const Mod& m : Mods()) {
            if (!model(m)) continue;
            any_model = true;
            char label[160];
            std::snprintf(label, sizeof(label), "%s (by %s)", m.name, m.author);
            bool missing = ModPackMissing(m.key);
            if (missing) ImGui::BeginDisabled();
            if (ImGui::Checkbox(label, m.on)) save = true;
            if (missing) {
                ImGui::SameLine();
                ImGui::TextUnformatted("(pack not installed)");
                ImGui::EndDisabled();
            }
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", m.tip);
        }
        if (!any_model) ImGui::TextDisabled("No character model add-ons.");
        ImGui::Separator();
        CpuCostumesButton();
        ImGui::Separator();
        ImGui::TextDisabled("Alternate costumes from add-on packs. Each needs its pack in the mods folder beside the exe.");
        ImGui::EndTabItem();
    };
    auto data_tab = [&] {   // the third tab: the player's own data mods (src/game/data_mods.cpp, MODDING.md)
        if (!ImGui::BeginTabItem("Data mods")) return;
        std::vector<DataMod>& mods = DataMods();
        bool changed = false;
        for (DataMod& m : mods) {
            char label[256];
            std::snprintf(label, sizeof(label), "%s%s%s (by %s)##%s", m.name.c_str(), m.version.empty() ? "" : " ",
                          m.version.c_str(), m.author.c_str(), m.folder.c_str());
            if (ImGui::Checkbox(label, &m.on)) changed = true;
            if (ImGui::IsItemHovered()) {
                std::string tip = m.description.empty() ? std::string("(no description)") : m.description;
                tip += "\n\nFolder: mods\\" + m.folder;
                if (m.requires_xl) tip += "\nNeeds Xtreme Legends installed.";
                if (m.active) {
                    char n[160];
                    std::snprintf(n, sizeof(n), "\nLoaded: %u archive files, %u media files%s.", m.files, m.media,
                                  m.textures ? ", textures" : "");
                    tip += n;
                }
                ImGui::SetTooltip("%s", tip.c_str());
            }
            if (m.on != m.active) {
                ImGui::SameLine();
                ImGui::TextDisabled(m.on ? "(on at the next start)" : "(off at the next start)");
            }
        }
        if (changed) DataModsSave();
        if (mods.empty()) ImGui::TextDisabled("No data mods installed.");
        ImGui::Separator();
        ImGui::TextDisabled("Mods you install: a folder each in mods\\ beside the exe, with a mod.toml (MODDING.md).");
        ImGui::TextDisabled("A change takes effect the next time the game starts.");
        ImGui::EndTabItem();
    };
    if (!ImGui::BeginTabItem("Mods")) {
        models_tab();
        data_tab();
        CodeModsTab();
        ImGui::EndTabBar();
        ImGui::Separator();
        ImGui::TextDisabled("F2 or Back + right stick click closes this.");
        if (ImGui::Button("Close")) open = false;
        ImGui::End();
        if (save) app::Save();
        if (!open) g_mods_open = false;
        return;
    }
    if (!typed[0]) whole = ImGui::GetWindowSize();
    SearchBox("##search", "Search the mods", typed, ImGui::GetFontSize() * 20);
    bool found = false;
    auto section = [&](const char* title, const char* also) {   // a heading of its own, if the search finds it
        if (!SearchHas(std::string(title) + " " + also, typed)) return false;
        ImGui::SeparatorText(title);
        return found = true;
    };
    const char* group = nullptr;
    auto autopilot = [&] {   // the last of the multiplayer section
        const char* name = "Autopilot for players 1 and 2 (by the PC port)";
        if (!SearchHas(std::string(name) + " AI " + kMultiplayer, typed)) return;
        found = true;
        if (!group || std::strcmp(group, kMultiplayer) != 0) ImGui::SeparatorText(group = kMultiplayer);
        ImGui::TextUnformatted(name);
        const char* tip = "The AI of the title screen's demo plays them: it marches to the nearest enemies and fights. For trying\n"
                          "things out alone: don't expect it to easily complete a battle for you. Switch it at any time, in a\n"
                          "battle too; the controller does nothing meanwhile but Start, the map and the camera (right stick).\n"
                          "Players 3 and 4 have it by themselves when nobody touches their controller. Off again when the game\n"
                          "is closed.";
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
        static const char* const kWho[4] = {"Off##ap", "Player 1##ap", "Player 2##ap", "Both##ap"};
        for (int k = 0; k < 4; k++) {
            if (k) ImGui::SameLine();
            ImGui::RadioButton(kWho[k], &AutoPlayers(), k);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
        }
        ImGui::Checkbox("They can't be beaten on autopilot", &AutoUnbeaten());
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("As in the demo: a hit leaves them at least 1 life. Off, they can lose the battle\n"
                              "(or be revived, with three or four people).");
    };
    bool multiplayer = false;
    for (const Mod& m : Mods()) {
        if (const bool now = !std::strcmp(m.group, kMultiplayer); now != multiplayer) {
            if (multiplayer) autopilot();
            multiplayer = now;
        }
        if (model(m) || !SearchHas(std::string(m.name) + " " + m.group + " " + m.author, typed)) continue;
        found = true;
        if (!group || std::strcmp(group, m.group) != 0) ImGui::SeparatorText(group = m.group);
        char label[160];
        std::snprintf(label, sizeof(label), "%s (by %s)", m.name, m.author);
        // an add-on whose files aren't there: greyed, with a note (as a voice type that isn't installed)
        bool missing = ModPackMissing(m.key);
        if (missing) ImGui::BeginDisabled();
        if (ImGui::Checkbox(label, m.on)) save = true;
        if (missing) {
            ImGui::SameLine();
            ImGui::TextUnformatted("(pack not installed)");
            ImGui::EndDisabled();
        }
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", m.tip);
    }
    if (section("CPU officers' costumes (by the PC port)", "outfits looks")) CpuCostumesButton();
    if (section("Battle music (by the PC port)", "menu songs tracks")) BattleMusicButton();
    if (section("Bodyguards as strong as their player (by the PC port)", "strength")) {
        int gs = int(std::min<uint32_t>(GuardStrength(), 2));
        const char* tip = "A bodyguard's hits are normally too weak to stagger officers. With this they get their weapon's\n"
                          "attack bonus, at least their player's attack and defense, full damage on officers and a player's\n"
                          "protection when low on life. Takes effect at once.";
        if (ImGui::RadioButton("Off##gs", &gs, 0)) save = true;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
        ImGui::SameLine();
        if (ImGui::RadioButton("When a player controls them##gs", &gs, 1)) save = true;
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s\n\nOnly while an extra controller plays the bodyguard.", tip);
        ImGui::SameLine();
        if (ImGui::RadioButton("Always##gs", &gs, 2)) save = true;
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s\n\nWarrior bodyguards have it when they fight by themselves too, which makes battles easier.", tip);
        GuardStrength() = uint32_t(gs);
    }
    if (section("Draw distance (by Michael)", "fog")) {
        int dd = int(std::min<uint32_t>(DrawDistance(), 2));
        const char* tip = "How far the battlefield is drawn before the fog. Medium: 11000 (fog from 10000). Highest:\n"
                          "20000 (fog from 19000), on every stage and in split screen. The game's own is\n"
                          "3000-8000 by stage, 3000 at most in split screen. Turning it off returns to the game's\n"
                          "gradually during the battle, or at once from the next.";
        if (ImGui::RadioButton("Game's##dd", &dd, 0)) save = true;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
        ImGui::SameLine();
        if (ImGui::RadioButton("Medium##dd", &dd, 1)) save = true;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
        ImGui::SameLine();
        if (ImGui::RadioButton("Highest (experimental)##dd", &dd, 2)) save = true;
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s\n\nExperimental: Highest draws much more than the game was made for, so scenery or objects may\n"
                              "still go missing in a few places. If you see that, use Medium or Game's.", tip);
        if (dd == 2)
            ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f),
                               "Experimental: scenery or objects may still go missing in a\n"
                               "few places. If you see that, use Medium or Game's.");
        DrawDistance() = uint32_t(dd);
    }
    const bool npcs = section("Play as NPCs (by Michael)", "characters officers troops weapon voice motion");
    std::span<const NpcChar> chars = NpcChars();
    constexpr int kPeople = 4;
    for (int p = 0; npcs && p < kPeople; p++) {
        char label[32];
        std::snprintf(label, sizeof(label), "Player %d as", p + 1);
        const bool guard = p > 1, can = !guard || GuardPlayers();
        if (!can) ImGui::BeginDisabled();
        if (ImGui::Checkbox(label, &NpcOn(p))) save = true;
        if (guard && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("Needs \"Extra controllers play the bodyguards\". Player %d's Warrior bodyguard is the character\n"
                              "chosen beside it, any officer or troop the CPU uses: pick any Warrior on the Bodyguards page\n"
                              "(Bodyguards: Xbox), or any officer on the Team Select, and this one takes his place, with his\n"
                              "life, Musou, attack, defense and weapon. If that character is in the battle, this is a second\n"
                              "one. Speaks the CPU's lines.\n"
                              "Takes effect from the next battle.", p - 1);
        if (!guard && ImGui::IsItemHovered())
            ImGui::SetTooltip("This player plays as the character chosen beside it, any officer or troop the CPU uses,\n"
                              "in place of the one picked on the character select. If that character is in the battle,\n"
                              "the player takes his place and role (e.g. Gongsun Zan at Hu Lao Gate). If both players\n"
                              "pick the same one, player 2 starts as a copy. Takes effect from the next battle.");
        ImGui::SameLine();
        if (!NpcOn(p)) ImGui::BeginDisabled();
        const NpcChar* cur = nullptr;
        for (const NpcChar& c : chars)
            if (c.id == NpcCharacter(p)) cur = &c;
        if (!cur) cur = &chars[0];
        char preview[64], combo[16];
        std::snprintf(preview, sizeof(preview), "%s (%03X)", cur->name, cur->id);
        std::snprintf(combo, sizeof(combo), "##npc%d", p);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16);
        if (const char* part; SearchCombo(combo, preview, "Type a name", part)) {
            bool any = false;
            for (const NpcChar& c : chars) {
                char item[64];
                std::snprintf(item, sizeof(item), "%s (%03X)", c.name, c.id);
                if (!SearchHas(item, part)) continue;
                any = true;
                ImGui::PushID(int(c.id));
                if (SearchItem(item, &c == cur)) {
                    NpcCharacter(p) = c.id;
                    save = true;
                }
                ImGui::PopID();
            }
            SearchComboEnd(any);
        }
        if (!NpcOn(p)) ImGui::EndDisabled();
        if (!can) ImGui::EndDisabled();
    }
    if (npcs) {
        bool any = NpcOn(0) || NpcOn(1) || (kPeople > 2 && (NpcOn(2) || NpcOn(3)));
        if (!any) ImGui::BeginDisabled();
        if (ImGui::Checkbox("NPC weapon", &NpcWeapon())) save = true;
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("The weapon the CPU gives that character, in place of the one picked in preparation. For the\n"
                              "full 5-hit moveset, pick a level 2 weapon on the preparation screen; the weapon level still\n"
                              "sets the moveset.");
        if (ImGui::Checkbox("Top weapon: closest playable moveset", &NpcClone())) save = true;
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("With a top weapon (the ones giving 6 attacks), a generic officer uses the closest\n"
                              "playable officer's version of its moveset: 6 attacks, C6 and his Musou. Spear: Ma Chao, or\n"
                              "Jiang Wei with the Player variation; halberd: Zhang Liao / Lu Meng; sword: Huang Zhong /\n"
                              "Gan Ning; ruler sword: Liu Bei, Yuan Shao (troop variation) / Sun Jian. Troops keep theirs.\n"
                              "Takes effect from the next battle.");
        if (ImGui::Checkbox("CPU voice", &NpcVoice())) save = true;
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("The character speaks the CPU officers' voice lines.");
        int motion = int(std::min<uint32_t>(NpcMotion(), 2));
        ImGui::TextUnformatted("Motion variation:");
        ImGui::SameLine();
        if (ImGui::RadioButton("Player", &motion, 0)) save = true;
        ImGui::SameLine();
        if (ImGui::RadioButton("CPU officer", &motion, 1)) save = true;
        ImGui::SameLine();
        if (ImGui::RadioButton("CPU troop", &motion, 2)) save = true;
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("NPC movesets have three variations with different attacks; the game picks one by the unit's\n"
                              "rank. Player is what you get without the officer or troop code.");
        NpcMotion() = uint32_t(motion);
        if (!any) ImGui::EndDisabled();
    }
    if (!found) ImGui::TextDisabled("Nothing found on this page. Costumes and the mods you installed have pages of their own.");
    ImGui::EndTabItem();
    models_tab();
    data_tab();
    CodeModsTab();
    ImGui::EndTabBar();

    ImGui::Separator();
    ImGui::TextDisabled("Ported PS2 cheats. Hover a mod for what it does and when a change takes effect.");
    ImGui::TextDisabled("F2 or Back + right stick click closes this.");
    if (ImGui::Button("Close")) open = false;
    ImGui::End();
    if (save) app::Save();
    if (!open) g_mods_open = false;
}

// The labels drawn over the game (the frame rate, the marks and words of the split screens): Arial Bold, as the sharp text's
// Arial (sharp_text.cpp), made at several sizes so that each is shown close to its own. The menus keep ImGui's own font,
// and so do the labels without Windows' font.
struct LabelSize {
    float size;
    ImFont* font;
};
LabelSize g_label_fonts[] = {{16, nullptr}, {20, nullptr}, {26, nullptr}, {32, nullptr}, {40, nullptr}, {52, nullptr}, {68, nullptr}, {90, nullptr}};

ImFont* LabelFont(float size) {
    for (const LabelSize& l : g_label_fonts)
        if (l.font && l.size >= size * 0.97f) return l.font;
    ImFont* last = std::end(g_label_fonts)[-1].font;
    return last ? last : ImGui::GetFont();
}

// F4: the frame rate in the top left corner, above the enemy's life bar: the pictures the screen gets and, with High
// refresh rate, the game's own frames
void FpsUi(double game) {
    if (g_fps_key.exchange(false)) {
        ShowFps() = !ShowFps();
        app::Save();
    }
    using clock = std::chrono::steady_clock;
    static auto since = clock::now();
    static uint64_t from = 0;
    static double shown = 0;
    const auto now = clock::now();
    const double s = std::chrono::duration<double>(now - since).count();
    if (s >= 0.5) {
        const uint64_t n = gpu::g_shown;
        shown = double(n - from) / s;
        from = n, since = now;
    }
    if (!ShowFps()) return;
    char text[64];
    if (HighRefresh())
        std::snprintf(text, sizeof(text), "%.0f fps (game %.0f)", shown, game);
    else
        std::snprintf(text, sizeof(text), "%.0f fps", shown);
    const float h = ImGui::GetIO().DisplaySize.y, size = std::max(13.0f, h * 0.02f), edge = std::max(1.0f, size / 13);
    const ImVec2 at(h * 0.008f, h * 0.005f);
    ImDrawList* d = ImGui::GetForegroundDrawList();
    for (int k = 0; k < 4; k++)   // a dark edge, to be read over anything
        d->AddText(LabelFont(size), size, ImVec2(at.x + (k & 1 ? edge : -edge), at.y + (k & 2 ? edge : -edge)), IM_COL32(0, 0, 0, 200), text);
    d->AddText(LabelFont(size), size, at, IM_COL32(255, 255, 255, 255), text);
}

constexpr ImU32 kPlayerColours[4] = {IM_COL32(0x60, 0xF0, 0x60, 255), IM_COL32(0xFF, 0xA0, 0x30, 255),
                                     IM_COL32(0x50, 0xD0, 0xFF, 255), IM_COL32(0xFF, 0x70, 0xD8, 255)};

// one or two screens: players 1 and 2 on autopilot, at the top of theirs, between the enemy's life bar and the map
static void PilotUi(const ImVec2& all) {
    const bool two = AutoTwo();
    ImDrawList* d = ImGui::GetForegroundDrawList();
    for (uint32_t p = 0; p < 2; p++) {
        if (!AutoShown(p)) continue;
        const float h = all.y, size = h * 0.029f, y = h * (two && p ? 0.515f : 0.015f), half = h * 0.105f, edge = std::max(1.0f, size / 16);
        char text[32];
        std::snprintf(text, sizeof(text), "%uP AUTOPILOT", p + 1);
        d->AddRectFilled(ImVec2(all.x / 2 - half, y), ImVec2(all.x / 2 + half, y + h * 0.037f), IM_COL32(0, 0, 0, 130), h * 0.008f);
        const ImVec2 at(all.x / 2 - LabelFont(size)->CalcTextSizeA(size, FLT_MAX, 0, text).x / 2, y + h * 0.003f);
        for (int c = 0; c < 4; c++)
            d->AddText(LabelFont(size), size, ImVec2(at.x + (c & 1 ? edge : -edge), at.y + (c & 2 ? edge : -edge)), IM_COL32(0, 0, 0, 220), text);
        d->AddText(LabelFont(size), size, at, kPlayerColours[p], text);
    }
}

// three or four screens, or the two of a challenge: a beaten character's says when it is back, and who is getting it up; one the
// AI plays, as nobody touches its controller, says so over the life bar
void BackUi() {
    const ImVec2 all = ImGui::GetIO().DisplaySize;
    const bool four = FourScreens();
    if (!four) PilotUi(all);
    const float w = std::min(all.x, all.y * (BattleWide() ? 16.0f / 9 : 4.0f / 3)), h = all.y;
    ImDrawList* d = ImGui::GetForegroundDrawList();
    for (int k = 0; k < (four ? 4 : 2); k++) {
        const int seconds = four ? ScreenBack(uint32_t(k)) : ChallengeBack(uint32_t(k));
        const int person = four ? ScreenPlayer(uint32_t(k)) : k;
        const bool low = (four ? k & 2 : k) != 0;
        const bool pilot = !seconds && four && ScreenPlayer(uint32_t(k)) < 2 && AutoShown(uint32_t(ScreenPlayer(uint32_t(k))));
        const bool alone = !seconds && (pilot || ScreenAuto(uint32_t(k)));
        if (!seconds && !alone) continue;
        const float x = four ? all.x / 2 + (k & 1 ? w : -w) / 4 : all.x / 2;
        const auto line = [&](const char* text, float size, float y, ImU32 colour) {
            const float edge = std::max(1.0f, size / 16);
            const ImVec2 at(x - LabelFont(size)->CalcTextSizeA(size, FLT_MAX, 0, text).x / 2, y);
            for (int c = 0; c < 4; c++)
                d->AddText(LabelFont(size), size, ImVec2(at.x + (c & 1 ? edge : -edge), at.y + (c & 2 ? edge : -edge)), IM_COL32(0, 0, 0, 220), text);
            d->AddText(LabelFont(size), size, at, colour, text);
        };
        char text[32];
        if (alone) {
            const int who = ScreenPlayer(uint32_t(k)) & 3;
            const float half = h * 0.105f, y = h * (k & 2 ? 0.838f : 0.338f);
            d->AddRectFilled(ImVec2(x - half, y), ImVec2(x + half, y + h * 0.060f), IM_COL32(0, 0, 0, 130), h * 0.008f);
            std::snprintf(text, sizeof(text), "%dP AUTOPILOT", who + 1);
            line(text, h * 0.029f, y + h * 0.003f, kPlayerColours[who]);
            line(pilot ? "F2: Autopilot" : "Move to take over", h * 0.020f, y + h * 0.034f, IM_COL32(255, 255, 255, 255));
            continue;
        }
        if (GuardFree()) std::snprintf(text, sizeof(text), "The others fight on");
        else if (GuardTeams()) std::snprintf(text, sizeof(text), "Your partner fights on");
        else std::snprintf(text, sizeof(text), "Back in %d", seconds);
        const float top = h * (low ? 0.70f : 0.20f);
        line("Defeated", h * 0.045f, top, IM_COL32(255, 90, 70, 255));
        int cool, by;
        float part;
        if (ReviveState(uint32_t(person), cool, part, by) != 3) {
            line(text, h * 0.032f, top + h * 0.055f, IM_COL32(255, 255, 255, 255));
            continue;
        }
        std::snprintf(text, sizeof(text), "%dP is reviving you", by + 1);
        line(text, h * 0.032f, top + h * 0.055f, IM_COL32(255, 255, 255, 255));
        const float half = h * 0.11f, y = top + h * 0.100f, tall = h * 0.014f, edge = std::max(1.0f, h * 0.002f);
        d->AddRectFilled(ImVec2(x - half - edge, y - edge), ImVec2(x + half + edge, y + tall + edge), IM_COL32(0, 0, 0, 220));
        d->AddRectFilled(ImVec2(x - half, y), ImVec2(x + half, y + tall), IM_COL32(70, 70, 70, 255));
        d->AddRectFilled(ImVec2(x - half, y), ImVec2(x - half + 2 * half * part, y + tall), kPlayerColours[by & 3]);
    }
}

// three or four screens: who is where, in the colours of the map's arrows (four_views.cpp). One that lies there: grey with the
// seconds until it can be got up, blinking when it can, a ring filling around it while someone does
static void MarksUi() {
    constexpr ImU32 kBlack = IM_COL32(0, 0, 0, 230), kWhite = IM_COL32(250, 250, 250, 255);
    const ImVec2 all = ImGui::GetIO().DisplaySize;
    const float w = std::min(all.x, all.y * (BattleWide() ? 16.0f / 9 : 4.0f / 3)), h = std::min(all.y, w * (BattleWide() ? 9.0f / 16 : 3.0f / 4));
    const float left = (all.x - w) / 2, top = (all.y - h) / 2, size = h * 0.030f, a = h * 0.013f;
    ImDrawList* d = ImGui::GetForegroundDrawList();
    for (uint32_t k = 0; k < 4; k++) {
        const ImVec2 q(left + (k & 1 ? w / 2 : 0), top + (k & 2 ? h / 2 : 0));
        d->PushClipRect(q, ImVec2(q.x + w / 2, q.y + h / 2));
        for (uint32_t i = 0; i < 4; i++) {
            float x, y;
            int way;
            if (!PlayerMark(k, i, x, y, way)) continue;
            const ImVec2 p(q.x + x * w / 2, q.y + y * h / 2);   // the arrow's tip
            static const float kDir[4][2] = {{0, 1}, {-1, 0}, {1, 0}, {0, -1}};
            const float dx = kDir[way][0], dy = kDir[way][1];
            const auto arrow = [&](float grow, ImU32 colour) {
                const float l = a * 1.25f + grow * 1.6f, s = a * 1.25f + grow * 1.6f, t = grow * 1.6f;
                d->AddTriangleFilled(ImVec2(p.x + dx * t, p.y + dy * t), ImVec2(p.x - dx * l - dy * s, p.y - dy * l + dx * s),
                                     ImVec2(p.x - dx * l + dy * s, p.y - dy * l - dx * s), colour);
            };
            const float edge = std::max(1.0f, size / 13);
            arrow(edge, kBlack), arrow(0, kWhite);
            int cool, by;
            float part;
            const int lies = ReviveState(i, cool, part, by);
            const bool dim = lies == 2 && std::fmod(ImGui::GetTime(), 0.8) > 0.5;
            const ImU32 colour = lies == 1 ? IM_COL32(170, 170, 170, 255) : dim ? IM_COL32(110, 110, 110, 255) : kPlayerColours[i];
            char text[16];
            if (lies == 1) std::snprintf(text, sizeof(text), "%uP %d:%02d", i + 1, cool / 60, cool % 60);
            else std::snprintf(text, sizeof(text), "%uP", i + 1);
            const ImVec2 box = LabelFont(size)->CalcTextSizeA(size, FLT_MAX, 0, text);
            const float ring = size * 0.95f;
            const float back = a * 1.4f + (lies >= 2 ? ring + edge * 2 : (dy ? box.y : box.x) / 2);
            const ImVec2 at(p.x - dx * back - box.x / 2, p.y - dy * back - box.y / 2);
            for (int cx = -1; cx <= 1; cx++)
                for (int cy = -1; cy <= 1; cy++)
                    if (cx || cy) d->AddText(LabelFont(size), size, ImVec2(at.x + cx * edge, at.y + cy * edge), kBlack, text);
            d->AddText(LabelFont(size), size, at, colour, text);
            d->AddText(LabelFont(size), size, ImVec2(at.x + edge / 2, at.y), colour, text);   // bolder
            if (lies != 3) continue;
            const ImVec2 middle(p.x - dx * back, p.y - dy * back);
            const float thick = std::max(2.0f, size * 0.18f), from = -1.5707963f;
            d->AddCircle(middle, ring, kBlack, 48, thick + edge * 2);
            d->AddCircle(middle, ring, IM_COL32(90, 90, 90, 255), 48, thick);
            d->PathArcTo(middle, ring, from, from + 6.2831853f * part, 48);
            d->PathStroke(colour, 0, thick);
        }
        d->PopClipRect();
    }
}

// a line on the character select or the results, `y` of its 448 lines down, `x` of 640 across
static void SelectLine(const char* text, float size, float y, ImU32 colour, float x = 30) {
    const ImVec2 all = ImGui::GetIO().DisplaySize;
    const float h = std::min(all.y, all.x * 3 / 4), unit = h / 448, left = (all.x - h * 4 / 3) / 2;
    // the places were chosen beside the console's 448 lines with the bar below: with the menus over the whole height
    // they go down, and out from the middle, as the pictures there do
    const float menu = MenuLine(1);
    y /= menu, x = 298.7f + (x - 298.7f) * MenuWide();   // (the picture's middle in these units: 320 * 448 / 480)
    ImDrawList* d = ImGui::GetForegroundDrawList();
    const float edge = std::max(1.0f, size * unit / 16);
    const ImVec2 at(left + x * unit, (all.y - h) / 2 + y * unit);
    for (int c = 0; c < 4; c++)
        d->AddText(LabelFont(size * unit), size * unit, ImVec2(at.x + (c & 1 ? edge : -edge), at.y + (c & 2 ? edge : -edge)), IM_COL32(0, 0, 0, 220), text);
    d->AddText(LabelFont(size * unit), size * unit, at, colour, text);
}

// a challenge's character select: players 3 and 4 join there (the game itself asks for player 2)
static void ChallengeJoinUi() {
    for (int k = 0; k < 2; k++) {
        const int state = ChallengeJoin(k);
        if (!state || (state == 1 && std::fmod(ImGui::GetTime(), 1.2) > 0.9)) continue;
        char text[32];
        std::snprintf(text, sizeof(text), state == 1 ? "%dP PRESS START" : "%dP JOINED", 3 + k);
        SelectLine(text, 16, 106.0f + 20 * float(k), kPlayerColours[2 + k]);
    }
}

// who won, 5 more than one
static void WinnerLine(int won, float size, float y, float x) {
    char text[24];
    std::snprintf(text, sizeof(text), "PLAYER %d WINS", won);
    SelectLine(won > 4 ? "DRAW" : text, size, y, won > 4 ? IM_COL32(255, 255, 255, 255) : kPlayerColours[won - 1], x);
}

// Endurance and Balancing Act for two to four: the K.O.s of all together, in the battle top centre, with three screens where they
// meet, with four above the map, which is there; on the results, whose pages are players 1 and 2 only, with everyone's own. Ironman: the team's total and its stages. Speed Demon and Combo Mania: who won there and on Xtreme's
// end screen (in its RANK's place), with everyone's points
static void ChallengeTeamUi() {
    int kos[4], kind = 0;
    const int what = ChallengeTeam(kos, kind);
    if (!what) return;
    if (kind == 3) {
        const bool end = what == 3;
        const float x = end ? 32.0f : 300.0f, y = end ? 178.0f : 280.0f;
        static const char* const kStages[3] = {"SPEED DEMON", "BALANCING ACT", "COMBO MANIA"};
        char text[40];
        std::snprintf(text, sizeof(text), "TEAM   %d", std::clamp(std::max(0, kos[0]) + std::max(0, kos[1]) + std::max(0, kos[2]), 0, 9999));
        SelectLine(text, end ? 22.0f : 26.0f, y, IM_COL32(255, 255, 255, 255), x);
        for (int s = 0; s < 3; s++) {
            if (kos[s] < 0) continue;
            std::snprintf(text, sizeof(text), "%s   %d", kStages[s], kos[s]);
            SelectLine(text, end ? 13.0f : 16.0f, y + (end ? 25.0f : 34.0f) + (end ? 15.0f : 20.0f) * float(s), IM_COL32(230, 215, 160, 255), x);
        }
        return;
    }
    if (kind) {
        const bool end = what == 3;
        const float x = end ? 32.0f : 300.0f, y = end ? 178.0f : 280.0f;
        if (const int won = ChallengeWon()) WinnerLine(won, end ? 22.0f : 26.0f, y, x);
        for (int p = 0, row = 0; p < 4 && kind == 2; p++) {
            if (kos[p] < 0) continue;
            char points[24];
            std::snprintf(points, sizeof(points), "%dP   %d PT", p + 1, kos[p]);
            SelectLine(points, 16, y + (end ? 28.0f : 34.0f) + 20 * float(row / 2), kPlayerColours[p], x + (row % 2 ? 120.0f : 0.0f));
            row++;
        }
        return;
    }
    int all = 0;
    for (const int k : kos) all += std::max(0, k);
    char text[32];
    if (what > 1) {
        const bool end = what == 3;
        const float x = end ? 32.0f : 300.0f, y = end ? 178.0f : 280.0f;
        std::snprintf(text, sizeof(text), "TEAM   %d K.O.s", all);
        SelectLine(text, end ? 22.0f : 26.0f, y, IM_COL32(255, 255, 255, 255), x);
        for (int p = 0, row = 0; p < 4; p++) {
            if (kos[p] < 0) continue;
            std::snprintf(text, sizeof(text), "%dP   %d", p + 1, kos[p]);
            SelectLine(text, 16, y + (end ? 28.0f : 34.0f) + 20 * float(row / 2), kPlayerColours[p], x + (row % 2 ? 120.0f : 0.0f));
            row++;
        }
        return;
    }
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    const bool four = FourScreens();
    const float h = size.y, high = h * 0.026f, half = h * 0.085f, tall = h * 0.032f, edge = std::max(1.0f, high / 16);
    // four_views.cpp's map: a square from 0.373 of the height on. Endurance's field begins at 0.463 in it, the bridge's anywhere
    const float y = !four ? h * (AutoShown(0) ? 0.057f : 0.015f) : !MapMiddle() ? h / 2 - tall / 2 : h * (ChallengeBridge() ? 0.335f : 0.413f);
    std::snprintf(text, sizeof(text), "TEAM  %d", all);
    ImDrawList* d = ImGui::GetForegroundDrawList();
    d->AddRectFilled(ImVec2(size.x / 2 - half, y), ImVec2(size.x / 2 + half, y + tall), IM_COL32(0, 0, 0, four ? 200 : 130), h * 0.008f);
    const ImVec2 at(size.x / 2 - LabelFont(high)->CalcTextSizeA(high, FLT_MAX, 0, text).x / 2, y + (tall - high) / 2);
    for (int c = 0; c < 4; c++)
        d->AddText(LabelFont(high), high, ImVec2(at.x + (c & 1 ? edge : -edge), at.y + (c & 2 ? edge : -edge)), IM_COL32(0, 0, 0, 220), text);
    d->AddText(LabelFont(high), high, at, IM_COL32(255, 255, 255, 255), text);
}

// Versus Mode two against two, a challenge for three or four: whose pick it is, under the select's own "1P CHARACTER SELECT"
// and "Controller port3"
static void TeamSelectUi() {
    static double won_until = 0;
    static int won = 0;
    int w = GuardWinner();
    if (!w) w = ChallengeWinner();
    if (w) won = w, won_until = ImGui::GetTime() + 8;
    const bool over = ImGui::GetTime() < won_until;
    int who = TeamSelect();
    if (!who && !over) return;
    const bool free = who > 3;
    if (free) who -= 3;
    const auto line = [](const char* words, float size, float y, ImU32 colour) { SelectLine(words, size, y, colour); };
    if (over && !who) {   // the game's own words know players 1 and 2 only
        WinnerLine(won, 32, 60, 30);
        return;
    }
    line(free ? "PLAYERS 3 AND 4" : "TEAM SELECT", 20, 106, IM_COL32(255, 255, 255, 255));
    if (free) {
        line(who == 1 ? "Player 3, alone" : who == 2 ? "Player 4, alone" : "The fourth one (AI)", 14, 128, kPlayerColours[who == 1 ? 2 : 3]);
        return;
    }
    line(who == 1 ? "Player 3, with player 1" : who == 2 ? "Player 4, with player 2" : "Player 2's partner (AI)", 14, 128,
         kPlayerColours[who == 1 ? 2 : 3]);
}

// the window is up, before the renderer reads the fonts
void LabelFontsLoad() {
    char path[MAX_PATH];
    const UINT n = GetWindowsDirectoryA(path, MAX_PATH);
    ImFontAtlas* fonts = ImGui::GetIO().Fonts;
    fonts->AddFontDefault();   // the menus'
    if (!n || n > MAX_PATH - 32) return;
    std::strcat(path, "\\Fonts\\arialbd.ttf");
    if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) {
        LOGW("labels: no %s, ImGui's own font", path);
        return;
    }
    ImFontConfig c;
    c.OversampleH = 2;
    for (LabelSize& l : g_label_fonts) l.font = fonts->AddFontFromFileTTF(path, l.size, &c);
}

void SettingsUi(double fps) {
    MarksUi();
    TeamSelectUi();
    ChallengeJoinUi();
    FpsUi(fps);
    BackUi();
    ChallengeTeamUi();
    ModsUi();
    if (!g_open) return;
    ImGuiIO& io = ImGui::GetIO();
    io.FontGlobalScale = std::max(1.0f, io.DisplaySize.y / 900.0f);
    // centred every frame: an auto-sized window has no size yet on its first frame
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    bool open = true;
    if (!ImGui::Begin("Dynasty Warriors 3 - Settings", &open,
                      ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::End();
        return;
    }
    app::Settings& s = app::Get();
    bool save = false, display = false;

    ImGui::SeparatorText("Display");
    if (ImGui::Checkbox("High refresh rate", &HighRefresh())) {
        HighRefreshApply();
        save = true;
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("For screens faster than 60 Hz: extra pictures are drawn between the game's own 60 frames a\n"
                          "second, up to your screen's refresh rate, so the camera and characters move more smoothly.\n"
                          "The game's speed stays the same. The HUD, names and some effects still move at 60, and\n"
                          "controls respond slightly later. Needs a faster graphics card: when it can't keep up,\n"
                          "fewer pictures are added. Does nothing on a 60 Hz screen.");
    if (ImGui::Checkbox("Show the frame rate (F4)", &ShowFps())) save = true;
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("In the top left corner: how many pictures a second your screen gets. With High refresh\n"
                          "rate, the game's own frames are beside it: they should stay at 60.");

    const char* casters[] = {"None", "Characters", "Objects", "All"};
    int shadows = int(std::min<uint32_t>(DynamicShadows(), kShadowsAll));
    if (ImGui::Combo("Dynamic shadows", &shadows, casters, 4)) {
        DynamicShadows() = uint32_t(shadows);
        save = true;
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Shadows of their own shape in battles.\n"
                          "Characters: people, horses and weapons, in place of the round shadows.\n"
                          "Objects: trees, buildings and other scenery.\n"
                          "All: both. If the game slows down, choose None.");
    const char* sizes[] = {"Low", "Normal", "High"};
    int quality = int(std::min<uint32_t>(ShadowQuality(), kShadowsHigh));
    ImGui::BeginDisabled(DynamicShadows() == kShadowsNone);
    if (ImGui::Combo("Shadow quality", &quality, sizes, 3)) {
        ShadowQuality() = uint32_t(quality);
        save = true;
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("How fine the dynamic shadows are.\n"
                          "Low: softer and rougher, for slower graphics cards.\n"
                          "High: sharper edges, for fast graphics cards.");

    if (ImGui::Checkbox("Sharp text", &SharpText())) {
        SharpTextApply();
        save = true;
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Dialogue, messages, menu help and the names in battle in smooth letters at your\n"
                          "screen's resolution, in the same places and sizes. Numbers and words that are part\n"
                          "of a picture stay as they are, as do Japanese, Korean and Chinese.");

    const char* modes[] = {"Fullscreen", "Borderless window", "Window"};
    int mode = int(s.display_mode);
    if (ImGui::Combo("Display mode", &mode, modes, 3)) {
        s.display_mode = app::DisplayMode(mode);
        save = display = true;
    }

    static std::vector<Res> res_list = Modes();
    int cur = 0;
    for (size_t i = 0; i < res_list.size(); i++)
        if (res_list[i].w == s.width && res_list[i].h == s.height) cur = int(i);
    if (ImGui::BeginCombo("Resolution", ResName(res_list[size_t(cur)]).c_str())) {
        for (size_t i = 0; i < res_list.size(); i++)
            if (ImGui::Selectable(ResName(res_list[i]).c_str(), int(i) == cur)) {
                s.width = res_list[i].w;
                s.height = res_list[i].h;
                save = display = true;
            }
        ImGui::EndCombo();
    }

    const char* aspects[] = {"Auto (from the screen)", "4:3 (original)", "16:9 (stretched)", "16:9 widescreen (wider view)"};
    int aspect = int(std::min(s.aspect, app::kAspectCount - 1));
    if (ImGui::Combo("Aspect ratio", &aspect, aspects, int(app::kAspectCount))) {
        s.aspect = uint32_t(aspect);
        save = true;
    }

    if (s.aspect == 3) {
        if (ImGui::Checkbox("Battle HUD at the screen edges", &HudEdges())) save = true;
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("16:9 widescreen: the battle HUD's left and right pieces sit at the screen's edges\n"
                              "instead of keeping the 4:3 layout in the middle. Dialogue and banners stay centred.");
    }
    const char* heights[] = {"Original", "Fill", "Fill, keep shape"};
    int menus = int(std::min<uint32_t>(MenuHeight(), kMenusKeepShape));
    if (ImGui::Combo("Menu height", &menus, heights, 3)) {
        MenuHeight() = uint32_t(menus);
        save = true;
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("The console's menus use 448 of the screen's 480 lines and leave a black bar below.\n"
                          "Original: as on the console, with the bar.\n"
                          "Fill: 7%% taller, down to the bottom.\n"
                          "Fill, keep shape: 7%% wider too, so nothing is stretched. Needs the 16:9 widescreen\n"
                          "aspect ratio; with the others it is the same as Fill.\n"
                          "By Duwang.");
    if (ImGui::Checkbox("VSync", &s.vsync)) save = true;

    ImGui::SeparatorText("Controls");
    if (ImGui::Button("Keyboard and mouse...")) g_keys_open = !g_keys_open;
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Play without a controller: WASD moves, J I L K are X Y B A, Shift and Space the triggers,\n"
                          "Enter Start, Tab Back, left and right click X and Y. Menus have keys of their own: arrows\n"
                          "and the wheel move, left click or Space confirm, right click or Backspace cancel, Esc Back.\n"
                          "Every key can be changed there.");
    if (ImGui::Checkbox("Mouse aims the bow", &MouseBowAim())) {
        save = true;
        input::MouseAimWanted(MouseBowAim());
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("With keyboard play on: while you hold the bow (right trigger), moving the mouse aims it\n"
                          "directly, and the game's auto-aim stays off until you put the bow away. Moving the stick\n"
                          "or the movement keys still aims as before. Speed and invert are in Keyboard and mouse...");
    if (ImGui::Checkbox("Right stick camera", &CameraStick())) {
        save = true;
        input::MouseLookWanted(CameraStick());
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("As the remaster: in battle the right stick turns the camera around your officer and raises\n"
                          "or lowers it. With keyboard play on, the mouse does it too (its speed and invert are in\n"
                          "Keyboard and mouse...). The left trigger still puts the camera back behind you.");
    if (ImGui::Checkbox("Soft reset: hold Back + Start", &g_soft_reset)) save = true;
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("As the PS2 versions' Select + Start: holding Back + Start for half a second restarts the game\n"
                          "(the logos and opening movie play again; Start skips them). Anything not saved is lost.");

    const char* icon_names[] = {"Auto (last used)", "Xbox", "PlayStation", "Keyboard and mouse"};
    bool icons_ready = ButtonIconsReady();
    uint32_t icons = std::min<uint32_t>(ButtonIcons(), 3);
    bool icons_open = ImGui::BeginCombo("Button icons", icon_names[icons]);
    if (!icons_open && ImGui::IsItemHovered())
        ImGui::SetTooltip("The buttons shown in battle and in the menus' prompts: Xbox (A B X Y, triggers, Back),\n"
                          "PlayStation (cross circle triangle square, L2 R2, Select) or your own keys and mouse buttons,\n"
                          "as set in Keyboard and mouse... Auto follows what you pressed last; the others stay as chosen.%s",
                          icons_ready ? "" : "\nPlayStation needs the pictures the setup makes from the XL disc: they are missing.");
    if (icons_open) {
        for (uint32_t i = 0; i < 4; i++)
            if (ImGui::Selectable(icon_names[i], i == icons, i == 2 && !icons_ready ? ImGuiSelectableFlags_Disabled : 0)) {
                ButtonIcons() = i;
                save = true;
            }
        ImGui::EndCombo();
    }
    if (icons == 0) {
        ImGui::SameLine();
        ImGui::TextDisabled(ButtonIconsKeys() ? "(keyboard)" : ButtonIconsPs() && icons_ready ? "(PlayStation)" : "(Xbox)");
    }

    ImGui::SeparatorText("Xtreme Legends");
    bool xl = XlMode();
    bool installed = XlInstalled();
    if (!installed) ImGui::BeginDisabled();
    if (ImGui::Checkbox(installed ? "XL content" : "XL content (not installed)", &xl)) {
        XlSet(xl);
        save = true;
    }
    if (!installed) ImGui::EndDisabled();
    if (!installed && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Xtreme Legends isn't installed: this game was set up from the Xbox disc alone.\n"
                          "To add it, run the setup again with your PS2 Dynasty Warriors 3: Xtreme Legends (USA) disc image.");
    else if (ImGui::IsItemHovered())
        ImGui::SetTooltip("On: the Xtreme Legends game. Off: the original Xbox game, unchanged.\n"
                          "With it on, the main menu asks XTREME or ORIGINAL (Musou, Free Mode, Challenge), as XL does:\n"
                          "- XTREME: XL's stages (Battle of Ru Nan, Hu Lao Gate, Wu Navy Skirmish and more), with their\n"
                          "  scripts, voices, movies, intro scenes and victory conditions, and the Xtreme challenges\n"
                          "  (Speed Demon, Balancing Act, Combo Mania, Ironman) with their rankings and rewards\n"
                          "- ORIGINAL: the base game's stages and challenges\n"
                          "In both: XL's title screen, opening and music, items, bodyguards, Options, Database, the\n"
                          "5th weapons with their unlock events, and Very Hard.\n"
                          "Switch it at the menus, not during a battle: stages change from the next load.\n"
                          "Installed by the setup with your Xtreme Legends disc.");
    // the rest of XL's options do nothing without XL installed (no XL hooks in the base game's code): greyed
    if (!installed) ImGui::BeginDisabled();
    {
        const char* systems[] = {"Follow XL content", "XL's", "The Xbox's"};
        int sys = int(std::min<uint32_t>(XlBgSystem(), 2));
        if (ImGui::Combo("Bodyguards", &sys, systems, 3)) {
            XlBgSystem() = uint32_t(sys);
            save = true;
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Which bodyguard system the game uses.\n"
                              "Follow XL content: XL's with XL content on (XTREME and ORIGINAL, as in XL), the Xbox's with it off.\n"
                              "XL's: XL's named units, growth and BG equipment in every mode, the base game's scenarios too.\n"
                              "The Xbox's: the Xbox's own bodyguards everywhere.\n"
                              "Switch it at the menus; a battle uses what was set when it loaded.");
    }
    // (the Xbox's own Warrior bodyguard has it too: not greyed without XL)
    if (!installed) ImGui::EndDisabled();
    if (ImGui::Checkbox("Warrior bodyguard: own weapon + items", &WarriorItems())) save = true;
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("A Warrior bodyguard (an officer as your bodyguard) fights with that officer's own weapon,\n"
                          "its attributes included, and the 5 items the officer has equipped, as when you play them.\n"
                          "Off: the officer's saved stats and weapon only, without attributes or items, as stock.\n"
                          "Takes effect from the next battle.");
    if (!installed) ImGui::BeginDisabled();
    {
        const char* modes[] = {"Follow XL content", "XL's", "The Xbox's", "Pick in Options"};
        int m = int(std::min<uint32_t>(XlVeryHardMode(), 3));
        if (ImGui::Combo("Very Hard", &m, modes, 4)) {
            XlVeryHardMode() = uint32_t(m);
            save = true;
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Which Very Hard a battle on Very Hard plays. XL's is harder than the Xbox's: enemy officers\n"
                              "have higher stats and an extra boost, use their equipment's bonuses, and enemy units are\n"
                              "stronger.\n"
                              "Follow XL content: XL's with XL content on, the Xbox's with it off.\n"
                              "XL's / The Xbox's: that one everywhere.\n"
                              "Pick in Options: with XL content on, Settings > Difficulty offers both, VERY HARD (the\n"
                              "Xbox's) and VERY HARD (XL).\n"
                              "Takes effect from the next battle.");
    }
    if (ImGui::Checkbox("XL's staff credits", &XlCreditsSetting())) save = true;
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("With XL content on, the staff roll after every Musou ending (the base game's stories too) is\n"
                          "Xtreme Legends' own (Director Hisashi Koinuma ...), as on the PS2.\n"
                          "Off, or with XL content off: the Xbox's staff roll.\n"
                          "Needs xl\\runan\\oped.ovl built with the credits (tools\\xl\\make_celebrations.py).");
    if (ImGui::Checkbox("Item descriptions: XL's smaller text", &XlSmallDescriptions())) save = true;
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("With XL content on, a rare item's description in its detail box (Preparation's Item page) uses\n"
                          "smaller letters, as XL's does, so XL's longer descriptions fit above the button guide.\n"
                          "Off, or with XL content off: the Xbox's size.");
    if (ImGui::Checkbox("Item page: XL's 8 x 5 grid", &XlItemGridXl())) save = true;
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Preparation's Item page, the Database's items and the results' All Items with XL's 40 items.\n"
                          "On: XL's own grid, all 40 items at once in 8 columns of 5 rows, smaller cells.\n"
                          "Off: the Xbox's 5-wide grid, scrolling down to XL's items.\n"
                          "Takes effect the next time the Item page opens.");
    if (ImGui::Checkbox("Battle notices: XL's wording", &XlNoticesSetting())) save = true;
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("With XL content on, the battle's generic notices (\"... has begun battle with ...\",\n"
                          "\"Enemy reinforcements have appeared!\", bodyguards' and officers' parting lines) use XL's own\n"
                          "translation, and on Novice a rare item's notice becomes XL's \"A treasure chest has appeared!\"\n"
                          "(XL's Japanese release shows it; the US one never did, its check missing the English text).\n"
                          "Off: the Xbox's wording, and the rare item's notice as it is.\n"
                          "Takes effect from the next battle. Needs xl\\runan\\notices.bin (tools\\xl\\make_notices.py).");
    if (ImGui::Checkbox("Custom bodyguard growth: separate panel", &XlBgCustomPanel())) save = true;
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("XL's bodyguards with the Custom growth type: where you spend their points after a battle.\n"
                          "Off: on XL's own bodyguard page of the results, as in XL.\n"
                          "On: in a separate panel over the results page.");
    if (ImGui::Checkbox("Show bodyguard member names", &XlBgMemberNames())) save = true;
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("XL's bodyguards in battle: each guard's Name/Life label shows its own member name from\n"
                          "the unit (members 1 to 8 in squad order) instead of \"Bodyguard\".\n"
                          "XL itself shows \"Bodyguard\" for every guard and only uses the member names in its menus.\n"
                          "Off, or with the Xbox's bodyguards: \"Bodyguard\", as stock.");
    if (ImGui::Checkbox("Free Mode: one stage list", &XlMergedFree())) save = true;
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("With XL content on, Free Mode skips the XTREME / ORIGINAL question: its stage select lists\n"
                          "every stage once, the base game's sides first, then XL's (tagged XTREME), each with its\n"
                          "DIFFICULTY flags, as the remasters do. Left / right on the sides crosses between them.\n"
                          "Off: the question, then that mode's stages, as XL. Musou and Challenge still ask.");
    if (ImGui::Checkbox("Musou Mode: one character list", &XlUnifiedMusou())) save = true;
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("With XL content on, Musou Mode's NEW GAME skips the XTREME / ORIGINAL question: its\n"
                          "character select lists every character with a story, as the remasters do. Diao Chan,\n"
                          "Lu Bu, Dong Zhuo, Yuan Shao, Zhang Jiao, Meng Huo and Zhu Rong play their XL stories\n"
                          "(XTREME); everyone else plays the base game's (ORIGINAL).\n"
                          "Off: the question, then that mode's characters, as XL.");
    if (ImGui::Checkbox("Shi Huan as XL's Hero", &ShiHuanHero())) save = true;
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("With XL content on, Cao Cao's officer Shi Huan uses the generic Hero model and stats (as Cao Hong,\n"
                          "Yue Jin and Yu Jin), as XL has him everywhere he appears.\n"
                          "Off: the base game's Private model and stats. Without XL content he is always the Private.\n"
                          "Takes effect from the next battle.");
    if (ImGui::Checkbox("Lady Guards: XL's colours", &XlBgLadyXl())) save = true;
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("With XL content or XL's bodyguards on, the Lady Guards (XL's Female bodyguards and the stage's)\n"
                          "wear XL's redone colour sheet: Blue, Red, Green, Purple, Yellow, White, Black and Peach.\n"
                          "Off: the Xbox's own Lady Guard, its copper and rose uniforms standing in for XL's colours.\n"
                          "Takes effect from the next battle.");
    if (!installed) ImGui::EndDisabled();

    ImGui::SeparatorText("Mods");
    if (ImGui::Button("Mods...")) g_mods_open = true;
    ImGui::SameLine();
    ImGui::TextDisabled("(F2, or Back + right stick click)");

    ImGui::SeparatorText("Voices");
    const char* voice_names[] = {"Original (Japanese)", "English voice mod: Type B", "English voice mod: Type C",
                                 "German voice mod: Type C", "German: Type B (DW2 German)", "French: Type C (DW4 French)",
                                 "French: Type B (DW2 French)"};
    int voice = int(std::min<uint32_t>(VoiceType(), 6));
    if (ImGui::BeginCombo("Voices", voice_names[voice])) {
        for (int i = 0; i < 7; i++) {
            bool installed = VoiceTypeInstalled(uint32_t(i));
            if (!installed) ImGui::BeginDisabled();
            if (ImGui::Selectable(voice_names[i], i == voice)) {
                VoiceSet(uint32_t(i));
                save = true;
            }
            if (!installed) ImGui::EndDisabled();
        }
        ImGui::EndCombo();
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("The voice mod's files are in voices\\ beside the exe (tools\\voices\\build_voices.py); the\n"
                          "game's own files stay as they are. Changes take effect from the next stage load.");
    if (ImGui::Checkbox("All voice lines for CPU officers", &CpuVoiceLines())) save = true;
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("CPU officers get the player's 10 lines (Attack 1, Special, Musou, True Musou and Damage 1\n"
                          "too) in place of the game's 5. PC only: voices\\<type>\\cpu beside the exe\n"
                          "(tools\\voices\\build_cpu_voices.py). Takes effect from the next stage load.");
    if (GermanHero1Installed()) {   // the add-on pack: only shown with it installed
        if (ImGui::Checkbox("German Type C: Hero 1 voice", &GermanHero1())) save = true;
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("With German Type C voices, the generic Hero speaks with DW4's Hero 1 voice (the DW3\n"
                              "German dub's actor) in place of Hero 2. Add-on: voices\\typeCde\\hero1 beside the exe.\n"
                              "Takes effect from the next stage load.");
    }

    ImGui::SeparatorText("Language");
    {
        const char* langs[] = {"Japanese", "Korean (language pack)", "Chinese PS2 (language pack)",
                               "Chinese RE (language pack)"};
        const char* missing[] = {"", "Korean (pack not installed)", "Chinese PS2 (pack not installed)",
                                 "Chinese RE (pack not installed)"};
        int lang = LanguageSetting() <= 3 ? int(LanguageSetting()) : 0;
        if (ImGui::BeginCombo("Japanese slot", langs[lang])) {
            for (int i = 0; i < 4; i++) {
                bool ok = i == 0 || SlotPackInstalled(uint32_t(i));
                if (!ok) ImGui::BeginDisabled();
                if (ImGui::Selectable(!ok ? missing[i] : langs[i], i == lang)) {
                    LanguageSetting() = uint32_t(i);
                    save = true;
                }
                if (!ok) ImGui::EndDisabled();
            }
            ImGui::EndCombo();
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("The language of the game's Japanese setting: Options > Settings > Subtitles: Japanese and\n"
                              "Vocals: Japanese. Korean needs the Korean language pack (lang\\korean beside the exe,\n"
                              "from the Korean XL disc); Chinese PS2 lang\\chinese_ps2 (the Taiwanese PS2 disc, XL from\n"
                              "the Remaster); Chinese RE lang\\chinese_re (all from the Remaster). The Options'\n"
                              "LANGUAGE row switches them while the game runs. Takes effect at the next start of the game.");
        const char* en_langs[] = {"English", "German (language pack)", "French (language pack)"};
        const char* en_missing[] = {"", "German (pack not installed)", "French (pack not installed)"};
        int en = EnglishSlotSetting() <= 2 ? int(EnglishSlotSetting()) : 0;
        if (ImGui::BeginCombo("English slot", en_langs[en])) {
            for (int i = 0; i < 3; i++) {
                bool ok = i == 0 || LangPackInstalled(uint32_t(i));
                if (!ok) ImGui::BeginDisabled();
                if (ImGui::Selectable(!ok ? en_missing[i] : en_langs[i], i == en)) {
                    EnglishSlotSetting() = uint32_t(i);
                    save = true;
                }
                if (!ok) ImGui::EndDisabled();
            }
            ImGui::EndCombo();
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("The language of the game's English setting: Options > Settings > Subtitles: English.\n"
                              "German and French need their language packs (lang\\german, lang\\french beside the exe,\n"
                              "from the PAL Xtreme Legends discs). Takes effect at the next start.");
        if ((LanguageSetting() <= 3 ? LanguageSetting() : 0) != SlotPack() || (EnglishSlotSetting() != 0) != GermanActive() ||
            (GermanActive() && EnglishSlotSetting() != ActivePackLanguage()))
            ImGui::TextDisabled("Restart the game to switch.");
    }

    ImGui::SeparatorText("Graphics");
    int pct = int(s.render_percent);
    if (ImGui::SliderInt("Render resolution", &pct, 25, 200, "%d%% of the screen")) {
        s.render_percent = uint32_t(pct);
        save = true;
    }
    app::Mode out = app::Output();
    ImGui::TextDisabled("Draws at %ux%u, %.1fx the Xbox's 480 lines", out.height * s.render_percent / 100 * 4 / 3,
                        out.height * s.render_percent / 100, out.height * s.render_percent / 100.0 / 480.0);

    const char* anisos[] = {"As the game sets it", "2x", "4x", "8x", "16x"};
    const uint32_t aniso_values[] = {0, 2, 4, 8, 16};
    int ai = 0;
    for (int i = 0; i < 5; i++)
        if (aniso_values[i] == s.aniso) ai = i;
    if (ImGui::Combo("Texture filtering", &ai, anisos, 5)) {
        s.aniso = aniso_values[ai];
        save = true;
    }

    ImGui::SeparatorText("Textures");
    if (ImGui::Checkbox("Use replacement textures (textures\\replacement)", &s.custom_textures)) save = true;
    if (ImGui::Checkbox("Dump the game's textures (textures\\dumps)", &s.dump_textures)) save = true;
    if (s.dump_textures) {
        const char* formats[] = {"PNG", "DDS"};
        int f = int(s.texture_dump_format);
        if (ImGui::Combo("Dump format", &f, formats, 2)) {
            s.texture_dump_format = uint32_t(f);
            save = true;
        }
    }

    ImGui::Separator();
    ImGui::TextDisabled("%.0f fps. The game itself stays at 60: its speed is tied to it.", fps);
    ImGui::TextDisabled("F1 or Back + left stick click closes this.");
    if (ImGui::Button("Close")) open = false;
    ImGui::SameLine();
    if (ImGui::Button("Quit game")) ImGui::OpenPopup("Quit?");
    // the same as closing the window (WM_CLOSE), the clean way out
    if (ImGui::BeginPopupModal("Quit?", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::Text("Quit Dynasty Warriors 3? Anything not saved in the game is lost.");
        if (ImGui::Button("Quit")) PostMessageW(static_cast<HWND>(app::Window()), WM_CLOSE, 0, 0);
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::End();
    if (input::KeyboardUi(&g_keys_open)) save = true;

    if (save) app::Save();
    if (display) app::ApplyDisplay();
    if (!open) g_open = false;
}

}  // namespace dw3
