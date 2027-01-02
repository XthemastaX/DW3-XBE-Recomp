#include "app/app.h"
#include "common/settings_ui.h"
#include "game/battle_music.h"
#include "game/code_mods.h"
#include "game/cpu_costumes.h"

namespace dw3 {
bool& XlBgCustomPanel();  // src/game/xl_bg_page.cpp: XL's Custom points on the page helper's panel (false: in place, as XL)
bool& XlBgLadyXl();       // src/game/xl_soldier_tex.cpp: the Lady Guards' look with XL content on (true: XL's sheet)
bool& XlBgMemberNames();  // src/game/xl_bg_names.cpp: XL guards show their member names in battle (false: "Bodyguard")
bool& ShiHuanHero();      // src/game/xl_shi_huan.cpp: Shi Huan as XL's generic Hero with XL content on (false: the Private)
bool& XlUnifiedMusou();   // src/game/xl_unified_musou.cpp: Musou Mode lists both modes' characters (no XTREME / ORIGINAL)
bool& XlMergedFree();     // src/game/xl_merged_free.cpp: Free Mode's stage select lists both modes' sides (no XTREME / ORIGINAL)
uint32_t& XlVeryHardMode();   // src/game/xl_novice.cpp: F1 "Very Hard": follow XL content / XL's / the Xbox's / in Options
bool& XlNoticesSetting();   // src/game/xl_notices.cpp: XL's wording of the battle notices
}

// what the runtime asks of the game; strings must be set, hooks may stay null
const app::GameInfo app::kGame = {
    .title = L"Dynasty Warriors 3",               // window and splash
    .short_title = L"DW3",               // message boxes
    .name = L"DW3",                      // window classes, crash dumps, handover event
    .log = "dw3",                        // log file prefix
    .settings = "settings.toml",          // settings file beside the exe
    .splash = L"splash",                  // optional splash.png or splash.bmp beside the exe
    .missing = L"The game is not set up yet. Run Setup.bat in the game's folder first: it asks for your disc images and gets the game ready.",
    .images = {{"default.xbe", "DW3"}},  // each recompiled xbe and its exe, for title launches
    .options = [] {  // game settings kept in the settings file, then each mod of the Mods screen
        std::vector<app::Option> v = {{"widescreen_hud_edges", &dw3::HudEdges(), nullptr}, {"menu_height", nullptr, &dw3::MenuHeight()}, {"high_refresh", &dw3::HighRefresh(), nullptr}, {"show_fps", &dw3::ShowFps(), nullptr}, {"shadows", nullptr, &dw3::DynamicShadows()}, {"shadow_quality", nullptr, &dw3::ShadowQuality()}, {"sharp_text", &dw3::SharpText(), nullptr}, {"xl_mode", &dw3::XlMode(), nullptr},
                                      {"voices", nullptr, &dw3::VoiceType()},
                                      {"language", nullptr, &dw3::LanguageSetting()},
                                      {"language_en", nullptr, &dw3::EnglishSlotSetting()},
                                      {"language_row", nullptr, &dw3::LanguageRowSetting()},
                                      {"vocals_dub", nullptr, &dw3::VocalsDubSetting()},
                                      {"cpu_voice_lines", &dw3::CpuVoiceLines(), nullptr},
                                      {"german_hero1", &dw3::GermanHero1(), nullptr},
                                      {"soft_reset", &dw3::SoftReset(), nullptr},
                                      {"camera_stick", &dw3::CameraStick(), nullptr},
                                      {"mouse_bow_aim", &dw3::MouseBowAim(), nullptr},
                                      {"button_icons", nullptr, &dw3::ButtonIcons()},
                                      {"xl_bodyguards", nullptr, &dw3::XlBgSystem()},
                                      {"xl_bg_custom_panel", &dw3::XlBgCustomPanel(), nullptr},
                                      {"xl_bg_lady_xl", &dw3::XlBgLadyXl(), nullptr},
                                      {"xl_bg_member_names", &dw3::XlBgMemberNames(), nullptr},
                                      {"warrior_items", &dw3::WarriorItems(), nullptr},
                                      {"xl_shi_huan_hero", &dw3::ShiHuanHero(), nullptr},
                                      {"xl_merged_free_mode", &dw3::XlMergedFree(), nullptr},
                                      {"xl_unified_musou", &dw3::XlUnifiedMusou(), nullptr},
                                      {"xl_very_hard", nullptr, &dw3::XlVeryHardMode()},
                                      {"xl_notices", &dw3::XlNoticesSetting(), nullptr},
                                      {"xl_item_grid", &dw3::XlItemGridXl(), nullptr},
                                      {"xl_credits", &dw3::XlCreditsSetting(), nullptr},
                                      {"xl_small_descriptions", &dw3::XlSmallDescriptions(), nullptr}};
        for (const dw3::Mod& m : dw3::Mods()) v.push_back({m.key, m.on, nullptr});
        v.insert(v.end(), {{"npc_on", &dw3::NpcOn(0), nullptr}, {"npc_on_p2", &dw3::NpcOn(1), nullptr}, {"npc_weapon", &dw3::NpcWeapon(), nullptr},
                           {"npc_voice", &dw3::NpcVoice(), nullptr}, {"npc_clone", &dw3::NpcClone(), nullptr}, {"npc_motion", nullptr, &dw3::NpcMotion()}, {"cpu_costumes_on", &dw3::CpuCostumesOn(), nullptr},
                           {"cpu_costumes_moves", &dw3::CpuCostumeMovesOn(), nullptr},
                           {"draw_distance", nullptr, &dw3::DrawDistance()},
                           {"guard_strength", nullptr, &dw3::GuardStrength()},
                           {"npc_character", nullptr, &dw3::NpcCharacter(0)},
                           {"npc_on_p3", &dw3::NpcOn(2), nullptr}, {"npc_on_p4", &dw3::NpcOn(3), nullptr},
                           {"npc_character_p3", nullptr, &dw3::NpcCharacter(2)}, {"npc_character_p4", nullptr, &dw3::NpcCharacter(3)},
                           {"npc_character_p2", nullptr, &dw3::NpcCharacter(1)}});
        return v;
    }(),
    .load = [](const void* t) {  // reads more from the settings file's toml::table
        dw3::CpuCostumesSettingsLoad(t);
        dw3::BattleMusicSettingsLoad(t);
    },
    .save = [](void* t) {  // writes more into it
        dw3::CpuCostumesSettingsSave(t);
        dw3::BattleMusicSettingsSave(t);
    },
    .init = [] {                          // after the settings load, before the window and boot (installs widescreen)
        dw3::SettingsInit();
        dw3::CodeModsInit();
    },
    .loaded = dw3::XlLoaded,              // image in memory, before its entry point runs (XL mode overlay, voices)
    .window = [](void*) { dw3::LabelFontsLoad(); },   // the game window is up, nothing drawn yet
    .message = dw3::SettingsMessage,      // window messages first; true takes one (F1: settings)
    .ui = dw3::SettingsUi,                // ImGui drawing each frame (the settings screen)
    .pad = dw3::SettingsPad,              // changes a polled pad (Back + left stick: settings; idle while open)
    .rumble = nullptr,                    // changes a rumble before it is set
    .keys = nullptr,                      // keyboard play's keys: the SDK's (WASD, J I L K)
    .in_menu = dw3::InMenu,               // menus and the battle's pause screen take the keyboard's menu keys
    .menu_keys = nullptr,                 // the SDK's menu keys (arrows and wheel, left click / Space, Esc Back)
    .code_hooks = dw3::CodeModHooks,      // the player's code mods: hooks the start-up build puts in
    .code_hooks_failed = dw3::CodeModHooksFailed,
    .code_config = dw3::GameCodeConfig,   // which of compiler\config's two the start-up build takes when Setup's note is gone
};
