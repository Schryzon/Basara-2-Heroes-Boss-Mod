# AGENTS.md - Sengoku Basara 2: Heroes PC Port (Boss Mode Fork)

## Project Overview

This repository (`Schryzon/Sengoku-Basara-2-Heroes-Port-PC`, GNU GPL-3.0) is an unofficial community fork of `krixsan/Sengoku-Basara-2-Heroes-Port-PC` (built on `PS2Recomp`). It adds Boss Mode combat hooks (with 4 challenge/speedrun difficulties), an overhauled Sengoku-themed in-game `F1` menu UI, an in-game `"Boss Mod by Schryzon"` credit overlay, and the Equipment Select (`cBriefing`) black-screen fix for *Sengoku Basara 2: Heroes* (`SLPM_668.48`, PCSX2 XOR CRC `CA857E71`).

## Ethical & Legal Guardrails

1. **Zero Copyrighted Game Assets:** Never commit PS2 disc images, extracted assets (`SLPM_668.48`, `LINKDATA.AFS`, `LINKDT01.AFS`, `LINKDT02.AFS`, `.irx`, `.iso`, `.chd`), or recompiled game code (`PS2Recomp/ps2xRuntime/src/runner/sub_*.cpp`, `entry_*.cpp`, or locally regenerated `ps2_recompiled_stubs.h` / `register_functions.cpp`).
2. **GNU GPL-3.0 Compliance:** Keep `LICENSE` / `LICENSE.md`, `DISCLAIMER.md`, and upstream attributions to `krixsan` and `PS2Recomp` intact. Mark modified files with modification notices and dates per GPL-3.0 Section 5.
3. **No Personal Machine Paths or Private Identity:** Use strictly `Schryzon` for fork credits; keep all committed code and documentation free of local user paths or machine-specific directories.

## Key Fork Files

- `PS2Recomp/ps2xRuntime/include/runtime/basara_boss_mod.h` - Public Boss Mode configuration (`Boss_Difficulty`: Easy/Normal/Hard/Extreme), telemetry, activation sequence tracking, and hook entrypoints.
- `PS2Recomp/ps2xRuntime/src/lib/basara_boss_mod.cpp` - 13 runtime combat/save hooks:
  - **4 Boss Mode Difficulties (`boss_difficulty`):**
    - `DIFF_EASY (0)`: Max 3 Battle Drive stocks (kills or Basara Gauge); Basara Art and Battle Drive are independent.
    - `DIFF_NORMAL (1, default)`: Max 1 Battle Drive stock (kills or Basara Gauge); independent gauges.
    - `DIFF_HARD (2)`: Max 1 Battle Drive stock (Basara Gauge only; kill-to-Drive blocked); Basara Art and Battle Drive mutually deplete each other; Basara Gauge auto-recovery at `HP <= 45%` (`+10 SP/f`), accelerating at Red HP (`HP <= 5000`, `ck_Moribund`, `+15 SP/f` bonus on top of native `+15 SP/f`).
    - `DIFF_EXTREME (3, True Boss)`: Max 1 Battle Drive stock (Basara Gauge only); Basara Art strictly blocked — Circle triggers `cPl::r1_Provoke` (`ACTION_PROVOKE = 15`) taunt animation instead; Battle Drive drains Basara Gauge; `HP <= 45%` + Red HP auto-recovery.
  - **Force-Loaded NPC Boss Charge Animation (`motNo = 97`, optional `seqNo = 97`):** Extracted on demand from the user's `LINKDATA.AFS` (`fid = 728 + mapped_pl_id`), allocated via `cMemory::alloc` (`0x001C54E0`), and relocated via `MtnOffsetToPhysicalAddress` (`0x001C89C8`).
  - **Fixed Boss Charge Audio:** Validates `*(room + 0xC4C)` as a CSE bank index (`0..63`) into `g_cse_banks[]` (`0x00562940`, cue count at `desc + 0x0C`) before calling `cSndSE::seReq3D(0x0052E8E0, bank, pl_id + 239, pl, ...)`; triggers `plSeReq3D(pl, 7, 189, pl)` aura hum; resolves voice character ID via `cPl::get_PlId` (`0x001EA8A0`) for forced-priority ADX battle cries (`cVoice::playVoice`, `a3 = 0, t0 = 0x08`) and instant SPU2 player shouts (`cPl::plSeReq3D`, bank `0`).
  - **Active-Charge Triangle Lock & Hyper-Armor:** Suppresses Triangle buffering during charge (`cPl::sub_move`, `cPl::r0_move`, `cPl::r1_Tame`) and maintains native super-armor (`cPl::ckSuperArmor` + poise `+0x670`).
  - **Optional Non-Destructive Unlock Everything:** Applied via `cGame::gameR1Title`, `cGame::gameR1PlayerSelect`, and `cGame::set_SaveDataFromCard`.
  - Live persistence to `boss_mod.ini`.
- `PS2Recomp/ps2xRuntime/src/lib/game_overrides.cpp` - Registers `basara::boss_mod::apply_overrides(runtime)` for `SLPM_668.48` (with un-emitted `missingAotEntries` stubs removed to prevent `cBriefing` indirect `JALR` null jumps).
- `PS2Recomp/ps2xRuntime/src/lib/ps2_runtime.cpp` - Renders `"Boss Mod by Schryzon · <Difficulty>"` right below `krixsan`'s bottom-right in-game credit overlay whenever Boss Mode is active (on boot and whenever activated or changed via `F1`).
- `PS2Recomp/ps2xRuntime/src/lib/ps2_debug_panel.cpp` - Sengoku Sumi Obsidian / Kintsugi Gold / Vermilion Crimson `F1` ImGui theme, player-friendly 4-difficulty `Boss Mode` tab (raw telemetry gated behind `Developer Mode`), `"Boss Mod by Schryzon"` Settings footer credit, and GPL-3.0 `About & Credits` tab.

## Build Guardrails

1. **Never edit generated `runner/*.cpp` files.** Place all gameplay hooks in `basara_boss_mod.cpp` registered through `game_overrides.cpp`.
2. **Never edit global headers included by generated `runner/*.cpp`** (`ps2_runtime.h`, `ps2_runtime_macros.h`) when making mod changes; isolate declarations in `basara_boss_mod.h`.
3. **Avoid cleaning incremental build directories** after compiling generated runner files; rebuild only `ps2_runtime` and `ps2EntryRunner`.
4. **Coding style for `basara_boss_mod.*`:** `Title_Snake_Case` structs/classes, `tiny_snake_case` functions/variables, `UPPER_SNAKE_CASE` enums/constants, flat control flow with early returns, and zero emojis in docs or comments.

## Verified `SLPM_668.48` Hook & Helper Addresses

- `0x001AE290` `cGame::gameR1Title()` *(hooked)*
- `0x001AE398` `cGame::gameR1PlayerSelect()` *(hooked)*
- `0x001AF818` `cGame::get_pRoom()` *(helper)*
- `0x001B2138` `cGame::set_SaveDataFromCard(void*)` *(hooked)*
- `0x001C54E0` `cMemory::alloc(...)` *(helper)*
- `0x001C89C8` `MtnOffsetToPhysicalAddress(void*)` *(helper)*
- `0x001DB760` `cPl::r0_move()` *(hooked)*
- `0x001DBCD8` `cPl::sub_move()` *(hooked)*
- `0x001E3048` `cPl::r1_Tame()` *(hooked)*
- `0x001E3338` `cPl::r1_Provoke()` *(state `15`, taunt target in Extreme)*
- `0x001E8CE0` `cPl::plGaugeCalc()` *(hooked)*
- `0x001EA8A0` `cPl::get_PlId()` *(helper)*
- `0x001EB3A0` `cPl::BasaraDamaLvUp(u8)` *(hooked)*
- `0x001EB3F8` `cPl::BasaraDamaLvUpSub(u8, bool)` *(hooked)*
- `0x001F7FF8` `cPl::ckSuperArmor()` *(hooked)*
- `0x001F87D8` `cPl::delAtkEffect()` *(helper)*
- `0x001F8D48` `cPl::BasaraDamaStartCheck()` *(hooked)*
- `0x001F9848` `cPl::spAdd(int)` *(hooked)*
- `0x001FAED8` `cPl::plSeReq3D(u8, u32, cObj*)` *(helper)*
- `0x001FB9A8` `cPl::ck_Moribund()` *(Red HP threshold `HP <= 5000`)*
- `0x001FC408` `cPl::plSpComboStartProc()` *(hooked)*
- `0x00218468` `cSndSE::seReq3D(...)` *(helper; bank handle in `g_cse_banks[]` @ `0x00562940`)*
- `0x00237608` `cVoice::playVoice(u32, u32, u32, u32, u32)` *(helper)*
