# Dynasty Warriors 3 PC port: code mods

A code mod changes how the game plays: with a Lua script, with opcode changes, or both. It is a folder in `mods\` beside
`DW3.exe`:

```
mods\
  my_mod\
    mod.toml      what the mod is, the addresses it hooks or patches, its options
    main.lua      the script (Lua 5.4), if it has one
    guard.asm     longer assembly, if it has some
```

Players turn it on in the game: **F2 > Code mods**. Code mods are off until then. Turning one off works at once, in
the middle of a battle too.

## What works and what doesn't

The port is not an emulator. The Xbox version's program is translated and compiled for the player's PC when the game
starts the first time.

- Addresses are the **Xbox version's**, the same on every PC and in every release of the port.
- Reading and writing the game's memory works.
- **Writing opcodes into memory does nothing.** To change code, hook its address or patch it in `mod.toml` (both below).
- PS2 codes, Remaster scripts and Cheat Engine tables don't load. The same effect has to be found in the Xbox program.
  PS2 codes are the closest: the Xbox code often matches the PS2 version function by function.

To read the Xbox program: after the first start, `compiler\work\DW3\x86_recomp.*.cpp` on your own PC holds every
instruction with its address (gone if you ticked "Delete the compiler files"). It is the game's code, so don't share it.

## mod.toml

```toml
name = "Default Harness"
author = "Gate Captain"
version = "1.0"
description = "Players start the battle on their character's own horse."
api = 1               # the version of this page the mod was made for
requires_xl = false   # true: only with Xtreme Legends installed

[[hook]]              # an address the script hooks
at = 0xB0C04
to = 0xB0BFD          # optional: where to jump when the script says so. "ret" leaves the function

[[option]]            # shown under the mod in F2
key = "life"
label = "Life (%)"
min = 10
max = 200
default = 100
```

Options: a whole number (`min`, `max`, `default`), a number (the same with a decimal point: `0.0`), a switch
(`default = true`) or a list (`choices = ["A", "B"]`, `default = 1`). The script reads them as `options.life`. A list
gives the number of the choice, from 1. Players can change them during a battle.

## Hooks

```lua
game.hook(0xB0C04, function(cpu)
  local kind = mem.u16(cpu.esi + 0x21A)
  return kind == 4 or kind == mem.u8(cpu.eax + 0x256)
end)
```

The function runs right before the instruction at that address, each time the game gets there. It can:

- read and change the registers: `cpu.eax`, `cpu.cx`, `cpu.dl`, `cpu.ah`, ... and `cpu.xmm0` to `xmm7`, `cpu.st0` to
  `st7`, `cpu.zf`, `cf`, `sf`, `of`. `cpu.esp` can only be read
- return `true` to jump to the hook's `to`. Anything else goes on as normal

What Cheat Engine scripts do, as hooks:

| In the script | Here |
|---|---|
| put another value in a register | set `cpu.ecx` and so on |
| leave an instruction out | `to` = the next instruction, `return true` |
| always or never take a jump | `to` = where it should go, `return true` |

Rules:
- Every hooked address is in `mod.toml`. A new or changed list needs a restart (**Restart now** in F2), and the
  game prepares itself again first.
- `at` and `to` are the start of an instruction, both in the same function. If not, the game says so and leaves the mod out.
- A jump may not leave out an address where the port has code of its own. Pick another place.
- `after = true` runs the function after the instruction instead.
- A hook in code that runs thousands of times a frame slows the game down.

## Opcode changes

A `[[patch]]` in `mod.toml` replaces some of the game's instructions. No script needed. It is x86 code for the Xbox
version, in one of three forms:

```toml
[[patch]]
at = 0xB0C1B
expect = "75 E0"            # the game's bytes there: whole instructions
bytes = "EB E0"             # as many new bytes. Here a jnz becomes a jmp

[[patch]]
at = 0xB0C1D
expect = "66 83 FA 05"      # cmp dx, 5
asm = '''                   # assembly, as long as you like
  cmp dl, [eax+0x256]
  je 0xB0BFD
  cmp dx, 5
'''

[[patch]]
at = 0xB049C
expect = "8B 46 20"
code = "start.asm"          # the same from a file in the mod's folder
```

- With `asm` and `code` the game goes on after the replaced bytes when your code reaches its end. `jmp back` does the same.
- The replaced instructions are gone: write them again if you still need them, like `cmp dx, 5` above.
- Registers and flags your code changes stay changed. `pushad`, `pushfd` ... `popfd`, `popad` keeps them.
- When `expect` isn't what the game has there, the mod is left out and F2 shows both.

The assembly is written like in Cheat Engine, with a few differences:

| | |
|---|---|
| hexadecimal numbers | `0x22C`, not `22C` |
| sizes | `mov byte ptr [eax], 5`, `mov dword ptr [eax], 5` |
| the game's addresses | `jmp 0xB047B`, `call 0x42630`, `mov eax, [0x3E4BB8]` |
| labels | `again:` ... `jnz again`. All patches of a mod see each other's |
| your own data | `runs: dd 0`, also `db`, `dw`, `.float 0.5`, `.asciz "text"`, `.space 64` |
| the player's options | `mov eax, [opt_life]`. An option with a decimal point is a float, the others are whole numbers |
| comments | `;` or `//` |

A script in the same mod finds your data with `game.label("runs")`: `mem.u32(game.label("runs"))`.

Rules:
- A new or changed patch needs a restart (**Restart now** in F2), and the game prepares itself again first. After that the
  switch in F2 works at once.
- Jumps go to the start of an instruction, calls to the start of a function. If not, the game says so and leaves the mod out.
- A patch may not cover an address where the port has code of its own. The port replaced drawing, sound and controllers
  altogether: a patch there does nothing.
- Your own functions can be called by name only, not through a pointer (`call eax`), and the game can't be given their address.
- Two mods can't patch the same instructions at the same time. The second one stays off and F2 says why.
- A mistake in a patch can freeze or crash the game. A script's mistake only stops the script, so prefer a hook for small things.
- 64 KB of code and data a mod.

## Memory

| | |
|---|---|
| `mem.u8(a)`, `u16`, `u32`, `i8`, `i16`, `i32`, `f32` | read (u: from 0 up, i: with a sign, f32: float) |
| `mem.set_u8(a, v)`, `set_u16`, `set_u32`, `set_f32` | write |
| `mem.bytes(a, n)`, `mem.set_bytes(a, s)` | many bytes, as a Lua string |
| `mem.text(a)` | text up to its zero byte |
| `mem.valid(a, n)` | false when the game has no memory there |
| `mem.alloc(n)` | memory of your own in the game's space |

Cheat Engine's names work too: `readByte`, `readSmallInteger`, `readInteger`, `readFloat`, `readPointer` and the same
with `write`. Pointers are 4 bytes. Reading an address without memory stops the mod, not the game.

## Events and timers

```lua
game.on("battle_start", function() ... end)   -- the first frame of a battle
game.on("battle_frame", function() ... end)   -- each frame of it, not while paused
game.on("battle_end", function() ... end)
game.on("frame", function() ... end)          -- each frame, in menus too
game.on("off", function() ... end)            -- the player turned the mod off: put things back

local t = game.every(100, function() ... end) -- every 100 ms, like a Cheat Engine timer
game.after(5000, function() ... end)          -- once, in 5 seconds
game.cancel(t)
```

`game.in_battle()`, `game.player(1)` (address of player 1's unit, or nil), `game.xl` (Xtreme Legends installed).

## The rest

- `shared.name = value` is seen by every code mod: numbers, text, true and false.
- `require "tables"` runs `tables.lua` from the mod's folder.
- `print(...)` writes to the newest file in `logs\`.
- While making a mod: change the files, then press **Reload** beside it in F2. No restart unless the hooks, patches or options
  changed. If they did, **Restart now** appears below the list.
- Scripts can't use files, other programs or the internet. A call may take a quarter of a second, a mod 64 MB of memory.
- A script with an error is stopped and F2 shows why.
- What a mod writes to memory can end up in the save. Before a new mod is turned on, the game copies the save to `save_backup\`.

## Two mods at one address

Both run, the one with the higher `priority` (a number in `mod.toml`) first, then by folder name. When one jumps, the
next doesn't run. A patch at the same address comes after every script's hook.
