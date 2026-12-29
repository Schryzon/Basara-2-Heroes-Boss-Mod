# AGENTS.md - Sengoku Basara 2: Heroes PC Port (Boss Mode Fork)

## Project Overview

This repository (`Schryzon/Sengoku-Basara-2-Heroes-Port-PC`, GNU GPL-3.0) is an unofficial community fork of `krixsan/Sengoku-Basara-2-Heroes-Port-PC` (built on `PS2Recomp`). It adds Boss Mode combat hooks, an overhauled Sengoku-themed in-game `F1` menu UI, and the Equipment Select (`cBriefing`) black-screen fix for *Sengoku Basara 2: Heroes* (`SLPM_668.48`, PCSX2 XOR CRC `CA857E71`).

## Ethical & Legal Guardrails

1. **Zero Copyrighted Game Assets:** Never commit PS2 disc images, extracted assets (`SLPM_668.48`, `LINKDATA.AFS`, `LINKDT01.AFS`, `LINKDT02.AFS`, `.irx`, `.iso`, `.chd`), or recompiled game code (`PS2Recomp/ps2xRuntime/src/runner/sub_*.cpp`, `entry_*.cpp`, or locally regenerated `ps2_recompiled_stubs.h` / `register_functions.cpp`).
2. **GNU GPL-3.0 Compliance:** Keep `LICENSE` / `LICENSE.md`, `DISCLAIMER.md`, and upstream attributions to `krixsan` and `PS2Recomp` intact. Mark modified files with modification notices and dates per GPL-3.0 Section 5.
3. **No Personal Machine Paths:** Keep all committed code and documentation free of local user paths or machine-specific directories.

## Key Fork Files

- `PS2Recomp/ps2xRuntime/include/runtime/basara_boss_mod.h` - Public Boss Mode configuration, telemetry, and hook entrypoints.
- `PS2Recomp/ps2xRuntime/src/lib/basara_boss_mod.cpp` - Boss Mode runtime hooks:
  - Force-loaded NPC boss charge animation (`motNo = 97`, optional `seqNo = 97`) extracted on demand from the user's `LINKDATA.AFS` (`fid = 728 + mapped_pl_id`), allocated via `cMemory::alloc` (`0x001C54E0`), and relocated via `MtnOffsetToPhysicalAddress` (`0x001C89C8`).
  - Boss charge audio via native stage SE (`cSndSE::seReq3D`), forced-priority ADX battle cries (`cVoice::playVoice`, `a3 = 0, t0 = 0x08`), and instant SPU2 player shouts (`cPl::plSeReq3D`, bank `0`).
  - Active-charge Triangle input lock (`cPl::sub_move`, `cPl::r0_move`, `cPl::r1_Tame`) and native hyper-armor (`cPl::ckSuperArmor` + poise `+0x670`).
  - Basara Gauge Full -> `+1` Battle Drive (`cPl::spAdd` -> `cPl::BasaraDamaLvUp`).
  - Optional non-destructive Unlock Everything (`cGame::gameR1Title`, `cGame::gameR1PlayerSelect`, `cGame::set_SaveDataFromCard`).
  - Live persistence to `boss_mod.ini`.
- `PS2Recomp/ps2xRuntime/src/lib/game_overrides.cpp` - Registers `basara::boss_mod::apply_overrides(runtime)` for `SLPM_668.48` (with un-emitted `missingAotEntries` stubs removed to prevent `cBriefing` indirect `JALR` null jumps).
- `PS2Recomp/ps2xRuntime/src/lib/ps2_debug_panel.cpp` - Sengoku Sumi Obsidian / Kintsugi Gold / Vermilion Crimson `F1` ImGui theme, dedicated top-level `Boss Mode` tab, and GPL-3.0 `About & Credits` tab.

## Build Guardrails

1. **Never edit generated `runner/*.cpp` files.** Place all gameplay hooks in `basara_boss_mod.cpp` registered through `game_overrides.cpp`.
2. **Never edit global headers included by generated `runner/*.cpp`** (`ps2_runtime.h`, `ps2_runtime_macros.h`) when making mod changes; isolate declarations in `basara_boss_mod.h`.
3. **Avoid cleaning incremental build directories** after compiling generated runner files; rebuild only `ps2_runtime` and `ps2EntryRunner`.
4. **Coding style for `basara_boss_mod.*`:** `Title_Snake_Case` structs/classes, `tiny_snake_case` functions/variables, `UPPER_SNAKE_CASE` enums/constants, flat control flow with early returns, and zero emojis in docs or comments.

## Verified `SLPM_668.48` Hook Addresses

- `0x001AE290` `cGame::gameR1Title()`
- `0x001AE398` `cGame::gameR1PlayerSelect()`
- `0x001AF818` `cGame::get_pRoom()`
- `0x001B2138` `cGame::set_SaveDataFromCard(void*)`
- `0x001C54E0` `cMemory::alloc(...)`
- `0x001C89C8` `MtnOffsetToPhysicalAddress(void*)`
- `0x001DB760` `cPl::r0_move()`
- `0x001DBCD8` `cPl::sub_move()`
- `0x001E3048` `cPl::r1_Tame()`
- `0x001EB3A0` `cPl::BasaraDamaLvUp(u8)`
- `0x001F7FF8` `cPl::ckSuperArmor()`
- `0x001F87D8` `cPl::delAtkEffect()`
- `0x001F9848` `cPl::spAdd(int)`
- `0x001FAED8` `cPl::plSeReq3D(u8, u32, cObj*)`
- `0x00218468` `cSndSE::seReq3D(...)`
- `0x00237608` `cVoice::playVoice(u32, u32, u32, u32, u32)`
