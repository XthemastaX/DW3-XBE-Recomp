#pragma once
#include <cstdint>
#include <cstring>
#include <span>

namespace input {
struct Pad;
}

// the PC settings screen (settings_ui.cpp) and the widescreen extension (widescreen.cpp), wired into app::kGame in
// game_info.cpp
namespace dw3 {
bool SettingsOpen();
void SettingsToggle();
void SettingsInit();
bool SettingsMessage(void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result);
void SettingsPad(int port, input::Pad& pad);
void SettingsUi(double fps);
void LabelFontsLoad();   // the sharp font of the labels over the game
void InstallWidescreen();
bool& HudEdges();  // widescreen_hud_edges in settings.toml
// menu_height in settings.toml: the menus over all 480 lines (src/game/taller_view.cpp, after Duwang's): the console's 448
// with the black bar, 7% taller, or as much wider too where there is room for it (16:9 wide; else as kMenusFill)
enum MenuHeights : uint32_t { kMenusOriginal, kMenusFill, kMenusKeepShape };
uint32_t& MenuHeight();
constexpr float kMenuTall = 480.0f / 448.0f;
// shadows in settings.toml: what casts a shadow of its own shape in battles (widescreen.cpp), characters or objects as bits
enum Shadows : uint32_t { kShadowsNone, kShadowsCharacters, kShadowsObjects, kShadowsAll };
uint32_t& DynamicShadows();
enum ShadowSizes : uint32_t { kShadowsLow, kShadowsNormal, kShadowsHigh };
uint32_t& ShadowQuality();   // shadow_quality in settings.toml: the size of the map they are drawn from
bool& SharpText();       // sharp_text in settings.toml: the letter font drawn at the screen's resolution (sharp_text.cpp)
void SharpTextApply();   // the setting as it is now, to the renderer
bool& HighRefresh();       // high_refresh in settings.toml: pictures drawn between the game's own 60 frames, at the screen's rate
void HighRefreshApply();   // the setting as it is now, to the renderer
bool& ShowFps();           // show_fps in settings.toml: the frame rate in the picture's top left corner (F4)
int TeamSelect();         // ... its second character select is on the screen: 1 player 3 picks, 2 player 4, 3 player 2 for the AI, + 3 all alone
bool GuardFree();         // ... everyone for themselves
int GuardWinner();        // ... and player 3 or 4 just won it, once
bool GuardTeams();        // Versus Mode two against two: who is beaten stays out (guard_versus.cpp)
bool& GuardPlayers();     // F2: controllers without a character play the bodyguards (guard_players.cpp)
bool PlayerMark(uint32_t quarter, uint32_t player, float& x, float& y, int& way);   // three or four screens: a player's marker
int ChallengeJoin(int k);        // the select of a challenge for up to four: player 3 + k: 0 nothing, 1 can press Start, 2 has joined
// a challenge for two to four: 1 Endurance's battle, 2 the results, 3 Xtreme's end screen; kind 0 Endurance, 1 Speed Demon, 2 Combo
// Mania; everyone's K.O.s or points, -1 nobody (guard_challenge.cpp)
int ChallengeTeam(int kos[4], int& kind);
int ChallengeWon();      // ... who won Speed Demon or Combo Mania: 1 to 4, 5 a draw, 0 nobody (yet)
int ChallengeWinner();   // ... the same, once
int ChallengeBack(uint32_t p);   // a challenge for two: seconds until player p is back, 0 it isn't down (guard_challenge.cpp)
int ScreenBack(uint32_t quarter);   // ... seconds until the character on that quarter is back, 0 it is there (four_views.cpp)
int ScreenPlayer(uint32_t quarter);   // ... and which player that is
int& AutoPlayers();       // F2, for tests: the demo's AI plays player 1 (1), player 2 (2) or both (3) (guard_auto.cpp)
bool& AutoUnbeaten();     // ... and they keep 1 life
bool AutoShown(uint32_t p);   // ... player p (0, 1) right now
bool AutoTwo();           // ... in a two player battle
bool FourScreens();       // three or four screens are up (four_views.cpp)
bool MapMiddle();         // ... four: the map is where they meet
bool ChallengeBridge();   // the challenge is Balancing Act (guard_challenge.cpp)
bool ScreenAuto(uint32_t quarter);   // ... its controller is left alone, the AI plays the character
int ReviveState(uint32_t person, int& seconds, float& part, int& by);   // guard_players.cpp
bool BattleWide();        // taller_view.cpp
bool& KeyboardAlone();    // ... and the keyboard has controller 1 to itself
bool& SoftReset(); // soft_reset in settings.toml: Back + Start quits a battle / restarts
bool& MouseBowAim(); // mouse_bow_aim in settings.toml: the mouse aims player 1's bow (src/game/bow_aim.cpp)
bool& CameraStick(); // camera_stick in settings.toml: the right stick turns the battle camera (src/game/camera_stick.cpp)
void SoftResetRequest();  // src/game/soft_reset.cpp
bool SoftResetPad(int port, input::Pad& pad);  // true: it holds the controllers
void SoftResetCombo(int port, bool down);       // Back + Start held on a controller now
bool InMenu();  // not in a battle, or its pause screen is up: keyboard play's menu keys (src/game/soft_reset.cpp)
// XL mode (src/game/xl_mode.cpp): Xtreme Legends content over the stock game
bool& XlMode();    // xl_mode in settings.toml
bool XlInstalled();   // the XL disc set up (patched default.xbe + xl\runan); without it XL content stays off
uint32_t& XlBgSystem();    // xl_bodyguards: 0 follow XL content, 1 XL's bodyguards, 2 the Xbox's (src/game/xl_bodyguards.cpp)
uint32_t& XlVeryHardMode();   // xl_very_hard: 0 follow XL content, 1 XL's, 2 the Xbox's, 3 picked in Options (src/game/xl_novice.cpp)
bool& XlItemGridXl();     // xl_item_grid: the Item page as XL's 8 x 5 grid, else the port's scrolling one (src/game/xl_items.cpp)
bool& XlCreditsSetting();  // xl_credits: XL's staff roll closes the Musou endings with XL content on (src/game/xl_celebration.cpp)
bool& XlSmallDescriptions();  // xl_small_descriptions: item descriptions in XL's smaller letters (src/game/xl_items.cpp)
bool& XlNoticesSetting();   // xl_notices: XL's wording of the battle notices + Novice's treasure chest (src/game/xl_notices.cpp)
bool& XlBgCustomPanel();   // xl_bg_custom_panel: XL's Custom bodyguard points on a panel (src/game/xl_bg_page.cpp)
bool& XlUnifiedMusou();    // xl_unified_musou: Musou Mode lists both modes' characters (src/game/xl_unified_musou.cpp)
bool& XlMergedFree();      // xl_merged_free_mode: Free Mode's stage select lists both modes' sides (src/game/xl_merged_free.cpp)
bool& ShiHuanHero();       // xl_shi_huan_hero: Shi Huan as XL's generic Hero with XL content on (src/game/xl_shi_huan.cpp)
bool& XlBgLadyXl();        // xl_bg_lady_xl: Lady Guards wear XL's sheet (true) or the Xbox's (src/game/xl_soldier_tex.cpp)
bool& WarriorItems();      // warrior_items: a Warrior bodyguard fights with its officer's own weapon + items (src/game/xl_items.cpp)
bool& XlBgMemberNames();   // xl_bg_member_names: XL's guards show their member names in battle (src/game/xl_bg_names.cpp)
void XlLoaded();   // image in memory, before its entry point
void XlSet(bool on);
// voices (src/game/voices.cpp): the game's own Japanese voices or the English voice mod's Type B / Type C
uint32_t& VoiceType();                    // voices in settings.toml: 0 original, 1 Type B, 2 Type C, 3 German C, 4 German B, 5 French C, 6 French B
bool VoiceTypeInstalled(uint32_t type);  // its files are in voices\ beside the exe
void VoiceApply();                       // the chosen type's player voice table into the game's memory
void VoiceSet(uint32_t type);
bool& CpuVoiceLines();                   // cpu_voice_lines: CPU officers' 10-line banks (voices\<type>\cpu)
bool& GermanHero1();                     // german_hero1: German Type C's Hero with the Hero 1 voice (add-on)
bool GermanHero1Installed();             // voices\typeCde\hero1 beside the exe
// the Options' VOCALS row (src/game/voices.cpp): a voice set (the dub of dialogue, narration and movies, and the
// combat voices) chosen apart from the text's language
uint32_t& VocalsDubSetting();            // vocals_dub in settings.toml: 0 English .. 6 中文 RE (unset: the text's)
bool VocalsRowWanted();                  // a voice add-on or a voice-carrying language pack is installed
uint32_t VocalsDub();                    // the dub now: 0 English, 1 Japanese, 2 German, 3 French, 4 Korean, 5-6 中文
uint32_t DubPal();                       // ... its English-slot pack (1 German, 2 French, 0 none)
uint32_t DubSlot();                      // ... its Japanese-slot pack (1 Korean, 2 中文 PS2, 3 中文 RE, 0 none)
// the Japanese slot's language packs (src/game/lang_korean.cpp): Korean, 中文 PS2 or 中文 RE in the game's Japanese
// slot (text and voices)
uint32_t& LanguageSetting();             // language in settings.toml: 0 Japanese, 1 Korean, 2 中文 PS2, 3 中文 RE
bool SlotPackInstalled(uint32_t p);      // lang\korean (1), lang\chinese_ps2 (2), lang\chinese_re (3) beside the exe
uint32_t SlotPack();                     // the pack in the slot now (0 Japanese)
bool SlotPackActive();                   // ... any
bool SlotSwitch(uint32_t p);             // ... now, while the game runs (true: it changed)
bool KoreanInstalled();                  // lang\korean beside the exe
bool KoreanActive();                     // Korean (only) in the slot now
// the German language pack (src/game/lang_german.cpp): German in the game's English slot (text)
uint32_t& EnglishSlotSetting();          // language_en in settings.toml: 0 English, 1 German, 2 French (next start)
bool GermanInstalled();                  // lang\german beside the exe
bool LangPackInstalled(uint32_t which);  // 1 lang\german, 2 lang\french
bool GermanActive();                     // a PAL language pack (German or French) this session
uint32_t ActivePackLanguage();           // that pack: 1 German, 2 French (0 none)
void SwitchPack(uint32_t which);         // the English slot's pack now, while the game runs (0 English)
uint32_t PackGeneration();               // pack switches so far (a screen's cached pack file reloads when it changes)
uint32_t& LanguageRowSetting();          // language_row in settings.toml: the Options' LANGUAGE value
uint32_t ServedPack();                   // the pack whose archive files are served (3 the Japanese pictures)
void LanguageRowChanged(uint32_t v);     // the LANGUAGE row set: the Japanese pack's pictures on or off
// more Free Mode battles (src/game/free_battles.cpp): the Musou-only battles in Free Mode
bool& FreeBattles();  // free_battles in settings.toml
// the Mods screen's list (src/game/mods.cpp): ported PS2 cheats, each saved as its key in settings.toml
struct Mod {
    const char *key, *group, *name, *author, *tip;
    bool* on;
};
std::span<const Mod> Mods();
// the Mods page's section for everything about two to four people (X, 1 Jan 2027)
inline constexpr char kMultiplayer[] = "Multiplayer (2 to 4 players)";
bool Wo2NuWaInstalled();  // src/game/wo2_nuwa.cpp: its add-on pack loaded (the Mods entry mod_wo2_nuwa greyed without)
bool Dw2LuBuInstalled();  // src/game/dw2_lubu.cpp: the same for mod_dw2_lubu
bool LingQiInstalled(int host);   // src/game/lingqi.cpp: the same for mod_lingqi (host 0, Lu Bu), mod_lingqi_lu_xun (1)
bool DongBaiAnyInstalled();   // src/game/dongbai.cpp: the same for mod_dongbai
bool GuinaifenInstalled();    // src/game/guinaifen.cpp: the same for mod_guinaifen
bool ZiluanInstalled();   // src/game/ziluan.cpp: the same for mod_ziluan
bool HuTaoInstalled();    // src/game/hutao.cpp: the same for mod_hutao
bool KafkaInstalled();    // src/game/kafka.cpp: the same for mod_kafka
bool RaidenInstalled();   // src/game/raiden.cpp: the same for mod_raiden
bool HuTaoMovesInstalled();  // ... its own moves' files (mod_hutao_moves)
bool Wo2NuWaDw5Installed();  // src/game/wo2_nuwa.cpp: the pack's DW5 moveset files (mod_wo2_nuwa_dw5)
// a Mods entry whose add-on pack isn't loaded (greyed, "(pack not installed)")
inline bool ModPackMissing(const char* key) {
    return (!std::strcmp(key, "mod_wo2_nuwa") && !Wo2NuWaInstalled()) ||
           (!std::strcmp(key, "mod_wo2_nuwa_dw5") && !Wo2NuWaDw5Installed()) ||
           (!std::strcmp(key, "mod_dw2_lubu") && !Dw2LuBuInstalled()) ||
           (!std::strcmp(key, "mod_lingqi") && !LingQiInstalled(0)) ||
           (!std::strcmp(key, "mod_lingqi_lu_xun") && !LingQiInstalled(1)) ||
           (!std::strcmp(key, "mod_dongbai") && !DongBaiAnyInstalled()) ||
           (!std::strcmp(key, "mod_guinaifen") && !GuinaifenInstalled()) ||
           (!std::strcmp(key, "mod_ziluan") && !ZiluanInstalled()) ||
           (!std::strcmp(key, "mod_hutao") && !HuTaoInstalled()) ||
           (!std::strcmp(key, "mod_kafka") && !KafkaInstalled()) ||
           (!std::strcmp(key, "mod_raiden") && !RaidenInstalled()) ||
           (!std::strcmp(key, "mod_hutao_moves") && !HuTaoMovesInstalled());
}
// play as NPCs (src/game/mods.cpp, Michael's PS2 cheat set): player 1 and/or 2 as any officer or troop the CPU uses
struct NpcChar {
    uint16_t id;  // the game's character number
    const char* name;
};
std::span<const NpcChar> NpcChars();
bool& NpcOn(int player);  // npc_on / npc_on_p2 in settings.toml; 2, 3: players 3 and 4, the Warrior bodyguards (guard_npc.cpp)
bool& NpcWeapon();        // npc_weapon: the CPU's weapon for that character
bool& NpcVoice();         // npc_voice: the CPU's voice lines
bool& NpcClone();         // npc_clone: a top weapon gives the closest playable moveset
uint32_t& NpcMotion();    // npc_motion: 0 the player's moveset variation, 1 the CPU officers', 2 the troops'
uint32_t& GuardStrength();  // guard_strength: bodyguards as strong as their player: 0 off, 1 played by a person, 2 always (guard_strength.cpp)
uint32_t& DrawDistance();  // draw_distance: 0 the game's, 1 medium, 2 highest
uint32_t& NpcCharacter(int player);  // npc_character / npc_character_p2: its id
// button icons (src/game/button_icons.cpp): Xbox or PlayStation button pictures in the HUD and menus
uint32_t& ButtonIcons();  // button_icons in settings.toml: 0 auto (last used), 1 Xbox, 2 PlayStation, 3 keyboard and mouse
bool ButtonIconsReady();   // the PlayStation pictures are in icons\playstation\ beside the exe
bool ButtonIconsPs();      // the controller pictures are PlayStation ones now
bool ButtonIconsKeys();    // the prompts show the keyboard and mouse now
}  // namespace dw3
