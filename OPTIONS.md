# Dynasty Warriors 3 PC port: options

Everything here can be switched on and off in the game, so you can try one thing at a time. Settings are saved in
`settings.toml` beside `DW3.exe`. Delete that file to go back to the defaults.

- **F1**: the settings window (display, controls, Xtreme Legends, voices, graphics).
- **F2**: the mods window (gameplay mods and fixes). On a controller: Back + right stick click.
- **F4**: shows or hides the frame rate.

Hover over any option in the game for the full description. Most options take effect at once; the tooltip says when
one waits for the next battle or menu.

## F1: settings

### Display
| Option | What it does |
|---|---|
| Display mode | Windowed, borderless or fullscreen. |
| Resolution | The window or screen size. |
| Aspect ratio | **4:3** as the Xbox, pillarboxed on a wide screen; **16:9 stretched**; **16:9-wide**: true widescreen (more of the battlefield, menus laid out for 16:9, with Gate Captain's menu layout). **Auto** follows your screen. |
| Battle HUD at the screen edges | With 16:9-wide: the battle HUD's side pieces sit at the screen's edges instead of in a 4:3 box. |
| Menu height | The console's menus use 448 of the screen's 480 lines and leave a black bar below. **Original**: as on the console. **Fill**: 7% taller, down to the bottom. **Fill, keep shape** (the default): 7% wider too, so nothing is stretched; this needs 16:9-wide, and is the same as Fill otherwise. Battles always fill the height. Also MENU HEIGHT in Options > Settings > PC OPTIONS. By Duwang. |
| VSync | Waits for the screen's refresh. The game runs at 60 fps either way. |
| High refresh rate | For screens faster than 60 Hz: draws extra pictures between the game's 60 frames, up to the screen's refresh rate. The game's speed doesn't change. The HUD, names and some effects stay at 60, and controls respond slightly later. Off by default; needs a faster graphics card. Also HIGH REFRESH in Options > Settings > PC OPTIONS. |
| Show the frame rate (F4) | In the top left corner: how many pictures a second your screen gets. With High refresh rate, also the game's own frames, which should stay at 60. |
| Dynamic shadows | Shadows of their own shape in battles. None: the game's round ones. Characters: people, horses and weapons. Objects: trees, buildings and other scenery. All: both. Also in PC Options as Shadows. |
| Shadow quality | How fine the dynamic shadows are. Low: softer and rougher, for slower graphics cards. High: sharper edges, for fast ones. Normal by default. Also in PC Options. |
| Sharp text | Dialogue, messages, menu help and the names in battle in smooth letters at your screen's resolution. Numbers and words in pictures stay as they are, as do Japanese, Korean and Chinese. |

### Controls
| Option | What it does |
|---|---|
| Mouse aims the bow | With keyboard and mouse, the mouse aims while you use a bow. |
| Right stick camera | The right stick turns the camera (the Xbox game has no camera control). |
| Soft reset: hold Back + Start | Back to the title screen, as on the Xbox. |
| Keyboard and mouse... | The key or mouse button for every controller button, for battles and for menus. The same for each action by name in Options > Settings > PC OPTIONS > CONTROLS, with the mouse's speed and direction. |
| Button icons | Xbox or PlayStation button pictures, or **Keyboard and mouse**: your own keys, as you set them. **Auto** follows what you pressed last (PlayStation for a DualShock / DualSense). PlayStation icons need the XL disc at setup. |

### Xtreme Legends
Greyed out when the game was set up from the Xbox disc alone. Run the setup again with your XL disc to add them.

| Option | What it does |
|---|---|
| XL content | **On**: the Xtreme Legends game. The main menu asks XTREME (XL's stages, challenges and stories) or ORIGINAL (the base game's), as XL does; XL's items, bodyguards, Options, Database, 5th weapons, Very Hard, title screen, opening and music are in both. **Off**: the original Xbox game, unchanged. Switch it at the menus, not in a battle. |
| Bodyguards | XL's named bodyguards with growth and equipment, or the Xbox's, or follow XL content. |
| Very Hard | XL's harder Very Hard, the Xbox's, follow XL content, or pick in the game's Options. |
| XL's staff credits | The staff roll after a Musou ending is XL's own. |
| Item descriptions: XL's smaller text | Rare items' descriptions in XL's smaller letters, so XL's longer texts fit. |
| Item page: XL's 8 x 5 grid | All 40 items at once, as XL. Off: the Xbox's grid, scrolling down to XL's items. |
| Battle notices: XL's wording | XL's translation of the battle's notices. |
| Custom bodyguard growth: separate panel | Where you spend Custom bodyguards' points after a battle. |
| Show bodyguard member names | Each XL bodyguard shows its own name in battle instead of "Bodyguard". |
| Free Mode: one stage list | Free Mode lists XTREME and ORIGINAL stages together (no question first), as the remasters. |
| Musou Mode: one character list | NEW GAME lists every story together (no question first), as the remasters. |
| Shi Huan as XL's Hero | Cao Cao's officer Shi Huan uses XL's Hero model and stats. |
| Lady Guards: XL's colours | XL's redone Lady Guard uniforms. |

### Voices
| Option | What it does |
|---|---|
| Voices | The game's own voices, or an installed voice pack (packs are separate downloads; one not installed is greyed). |
| All voice lines for CPU officers | CPU officers use their whole set of voice lines. |

### Graphics and textures
| Option | What it does |
|---|---|
| Render resolution | 25-200% of the screen: higher is sharper, lower is faster. |
| Texture filtering | Off to 16x anisotropic. |
| Use replacement textures | Loads texture packs from `textures\replacement`. |
| Dump the game's textures | Saves the game's textures into `textures\dumps` (for making packs). |

## Three and four players

Up to four people can play on one PC, each with their own controller (the keyboard counts as one).

**Set up**
1. Press F2. In **Multiplayer (2 to 4 players)**, switch on **Extra controllers play the bodyguards**.
2. Switch on **... with a screen for each** to give everyone their own part of the screen.
3. Start a mode below. Player 2 presses Start on the character select first, then players 3 and 4. After players 1 and 2 have
   picked, players 3 and 4 pick their officers.

**Modes**
- **Free Mode and Musou Mode**: up to four together. Player 3 fights beside player 1, player 4 beside player 2. What they
  defeat counts for that player, and so do the weapons and items they find. After loading a campaign, everyone joins at the
  Preparation.
- **Versus Mode**: three or four. **Team Battle**: players 1 and 3 against players 2 and 4. **Free-for-All**: the last one
  standing wins. With three people the computer plays the fourth.
- **Challenge Mode**: two to four. **Time Attack** and **Endurance**: together. The other four need Xtreme Legends:
  **Balancing Act** is together, **Speed Demon** is a race, in **Combo Mania** everyone has a score of their own, and
  **Ironman** is those three in a row as a team. Results have their own rankings.

**Good to know**
- In Free Mode, don't choose WARRIOR BODYGUARD for the battle: nobody can join then.
- A beaten player can be revived: stand next to them for 2 seconds. Otherwise they come back after 30 seconds, at a gate where
  the map has one. In Free and Musou Mode the battle is lost only when everyone is down at once. Nobody comes back in Versus
  Mode.
- If player 3 or 4 doesn't touch the controller for 5 seconds, the computer plays their officer until they do. Not in a
  challenge.
- Four screens in a big battle are a lot of work for the PC. If it stutters, switch **High refresh rate** off in F1 first, then
  lower **Render resolution**, then **Dynamic shadows**.

## F2: mods

Ported PS2 cheats and fixes. Credits: **Michael** (his DW3 / XL PS2 codes), **Gate Captain** (More Free Mode
Battles, and the 16:9 menu layout), the DW3 Remaster's two items, and the PC port's own.

The page has a search box, and so have the long lists: the NPCs, the music tracks and the CPU officers' costumes. Type any
part of a name.

| Mod | By | Default | What it does |
|---|---|---|---|
| More Free Mode battles | Gate Captain | **on** | Mountain Bandit Campaign, Rogue Fortress and Pirate Attack in Free Mode. |
| Any officer as Warrior bodyguard | PC port | off | Free Mode's WARRIOR BODYGUARD list has every unlocked officer in every battle, your own and your allies included. |
| Free Mode: officers retreat instead of dying | the PC port | off | Free Mode always shows a beaten officer's death scene; with this they retreat instead, with their own retreat lines. They are out of the battle all the same. The scenes certain battles have of their own and Musou Mode stay as they are. |
| Extra controllers play the bodyguards | PC port | off | Three or four players: see [Three and four players](#three-and-four-players). |
| ... stand next to a fallen teammate to revive them | PC port | **on** | Two seconds beside them, without being hit, and they get up with half their life. Someone revived can't be again for a minute. |
| ... players 3 and 4 as strong as players 1 and 2, growth items for all | PC port | **on** | In battle, players 3 and 4 have at least the stats of the better of players 1 and 2, and a weapon as good (up to the 3rd). Nobody gets weaker. Growth items anyone picks up count for everyone. |
| ... keyboard plays alone, controllers come after it | PC port | off | The keyboard is player 1 by itself and the first gamepad player 2. |
| ... with a screen for each | PC port | off | Each player has their own part of the screen and camera, free to go anywhere. With three, the map has the last quarter. |
| ... Versus Mode for three or four | PC port | **on** | Team Battle or Free-for-All, asked when you choose Versus Mode. |
| Autopilot for players 1 and 2 | PC port | off | The computer plays player 1, player 2 or both: it marches to the nearest enemies and fights. Handy for trying things out alone, but don't expect it to easily complete a battle for you. Challenge results it had a part in aren't kept. **They can't be beaten on autopilot**: a hit always leaves them some life. Off again when the game is closed. |
| No deadlocks between players | the PC port | off | When two players' weapons lock in Versus Mode, both stagger as after a lost deadlock: no button mashing, no winner, and the Musou gauges stay. |
| Joint Musou with your Warrior bodyguard | PC port | off | The joint Musou with your Warrior is also ready when they fill their Musou gauge fighting, once after a full-Musou pickup, and while an Imperial Seal lasts (normally once for every 100 K.O.s). Your gauge pulses green when it is. With two players, each has it with their own Warrior (Bodyguards: Xbox). A Warrior played by a person has to press Musou too, and can start it. |
| No pause before a Musou attack | Michael | off | No freeze when you start a Musou attack (a joint Musou keeps it). |
| Pick up items while mounted | Michael | off | Ride over items to pick them up, as in DW4 / DW5. |
| Show all officers on the map | Michael | off | Sub-officers get officer dots on the full map. |
| No turn lock | Michael | off | Turn freely while your attacks hit (everyone, as the PS2 cheat). |
| True Musou finisher for generic officers | Michael | off | Generic officers' True Musou ends with its own finisher. |
| Top weapons give generic movesets their 5th attack and C5 | PC port | off | For playing as an NPC with a top weapon. |
| Empires True Musou finisher timing | Michael | off | Generic officers' Musou finishers play at DW4 Empires' pace. |
| Loading screen minigame (cut content) | PC port | off | The unused slot machine pictures on the Now Loading screen, playable: the confirm button stops the reels. The battle waits while you play, starts by itself after 3 seconds if you don't, or at once with Start or cancel. |
| Mounted 6th attack and C6 for generic officers | Michael | off | For playing as an NPC on a horse with a top weapon. |
| Joint Musou for generic movesets | PC port | **on** | Fixes the generic movesets' broken joint Musou finisher. |
| Distant battle sounds cut off as on the PS2 | PC port | **on** | Fights far across the map are silent, as in the PS2 version; the Xbox version plays them all. |
| Quieter battle sounds off screen | PC port | off | Fights out of the picture are quieter, the further ones silent. Anyone close to you stays at full volume. |
| Your defeat cry plays to its end | PC port | **on** | The end of battle music no longer cuts off your officer's cry. |
| Nanman Campaign escort fix | PC port | off | XL only: the Peasants walk to their escape point instead of wandering. |
| Officers keep fighting when their commander falls | Michael | off | No retreat when a commander is defeated. |
| AI walk on LB | Michael | off | Hold LB while moving for the CPU officers' guarded walk. |
| Bodyguard formation | Michael | off | Your bodyguards keep formation around you. |
| Walk through gates | Michael | off | Pass gate entry points on foot (lifts other player-only bounds too). Without it, players 3 and 4 are held back at the gates as well. |
| Crowds: up to 48 units drawn at once | PC port | off | Up to 48 characters in view (24 per player in split screen). Needs a faster processor. From the next battle. |
| True Musou close-up | DW3 Remaster | off | The camera goes in close on your character as a True Musou starts, then back (not in a joint Musou). |
| Six Secret Teachings | DW3 Remaster | off | Triple merit from battles. |
| Guardian Secrets | DW3 Remaster | off | Bodyguards grow 50% faster. |
| CPU officers' costumes... | PC port | the game's own | In its own window: the look of each of the 41 officers when the computer plays them. Another color, or a costume from an add-on pack. |
| Battle and menu music... | PC port | the game's own | The music battles play (one track for all battles, per stage, or per theme: every time the game plays Arena, Tyrant or another of its 24 battle themes, also from an event; a stage's pick wins over its theme's, that one over All battles) and the menus' (main menu, Musou / Free Mode select and briefing, results, Options and Database, Game Over), plus the victory and defeat jingles. Any DW3 track, an add-on pack's (`mods\<pack>\music`) or another Dynasty Warriors game's that the setup imported (`music\<game>`, e.g. DW4's from your DW4 disc; a quieter game's music is raised to DW3's loudness). From the next battle; a menu's from the next time its music starts. |
| ... Keep my music when an event changes it | PC port | off | In that window: the music picked for a battle plays on when an event would start another track, such as Lu Bu's theme. Stages left at their own music still change, and the victory and defeat jingles still play. |
| ... Music volume | PC port | 100% | In that window: how loud all music plays, 0 to 400% of the game's own BGM volume, if it is too quiet against the sound effects. At once; over 100% a limiter keeps it from crackling. Sound effects, voices and movies stay as they are. **Only in battles** (off) leaves the menus, briefing and results at the game's own volume. |
| ... Origins themes (*) | PC port | 100% | In that window, once Origins' music is imported: the volume of its battle themes marked *, in place of Music volume. They are quieter when only some of their instruments play. |
| ... Origins state (*) | PC port | **Dynamic** | In that window, once Dynasty Warriors: Origins' music is imported: how its battle themes marked * play. Dynamic: they change with the battle, as in Origins. Fewer instruments with few enemies around you, drums alone in a duel, no lead in your Musou attack, percussion and orchestra up near the enemy commander, no drums while paused. Or one version all the time: Normal (all instruments), State 1, State 2, Out of combat, Duel, Rage, Climax or Paused. A change is heard at once. |
| Bodyguards as strong as their player | PC port | off | Bodyguards' hits are normally too weak to stagger officers. **Always**: they get their weapon's attack bonus, at least their player's attack and defense, full damage on officers and a player's protection when low on life. This makes battles easier. **When a player controls them**: only while an extra controller plays the bodyguard. At once. |
| Draw distance | Michael | the game's | How far the battlefield is drawn before the fog. **Medium** and **Highest** go further, in split screen too. Highest is experimental: scenery or objects may still go missing in a few places. |
| Play as NPCs | Michael | off | Player 1, 2, 3 or 4 plays as any officer or troop the CPU uses, with a choice of weapon, voice and moves. From the next battle. |

F2 has three more pages, all for what you add in the `mods` folder:

- **Character models** has the switches of the costume mods, which come as add-on packs. A costume is grayed out until its
  pack is installed. Pick it with left / right on the character select. That picker is part of the Xtreme Legends content,
  so the costumes need the game set up with your XL disc; they work with XL content on or off.
- **Data mods** replace models, textures, sounds and other files. They change at the next start. To make one, see MODDING.md.
- **Code mods** change how the game plays, with Lua scripts or opcode changes. They are off until you turn them on. A new
  one may need a restart: **Restart now** appears below the list. To make one, see CODE_MODS.md.

## Folders beside DW3.exe

| Folder | What it is |
|---|---|
| `assets` | The Xbox game's files (made by the setup from your disc). |
| `xl\runan` | Xtreme Legends content (made by the setup from your XL disc). |
| `data` | Base-game pictures the setup makes (the QUIT GAME orb). |
| `hdd` | Saves. Back up `hdd\E\UDATA` to keep your progress. |
| `voices`, `mods`, `textures\replacement` | Add-on packs you install yourself. |
| `music` | Other Dynasty Warriors games' music for Battle music (made by the setup from your discs, e.g. `music\dw4`). |
| `icons\playstation` | PlayStation button pictures (made by the setup with the XL disc). |
| `logs` | Logs, useful when reporting a problem. |
