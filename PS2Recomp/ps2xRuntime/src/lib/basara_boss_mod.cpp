// SPDX-License-Identifier: GPL-3.0-or-later
// Boss Mode Mod for Sengoku Basara 2: Heroes PC Port (SLPM_668.48).
// Created 2026-12-29 by Schryzon, forked from krixsan/Sengoku-Basara-2-Heroes-Port-PC (PS2Recomp).
// Updated 2026-12-30: Added 4 Boss Mode difficulties (Easy/Normal/Hard/Extreme) and fixed native boss charge SE bank lookup.
#include "runtime/basara_boss_mod.h"

#include "Kernel/Stubs/CD.h"
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "runtime/host_archive_cache.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace basara::boss_mod
{
    namespace
    {
        // Verified SLPM_668.48 (PCSX2 CRC CA857E71) function and singleton addresses from SNR2 export table.
        enum Guest_Address : uint32_t
        {
            ADDR_GAME_R1_TITLE = 0x001AE290u,
            ADDR_GAME_R1_PLAYER_SELECT = 0x001AE398u,
            ADDR_GET_P_ROOM = 0x001AF818u,
            ADDR_SET_SAVE_FROM_CARD = 0x001B2138u,
            ADDR_MEM_ALLOC = 0x001C54E0u,
            ADDR_MTN_OFFSET_TO_PHYS = 0x001C89C8u,
            ADDR_R0_MOVE = 0x001DB760u,
            ADDR_SUB_MOVE = 0x001DBCD8u,
            ADDR_R1_TAME = 0x001E3048u,
            ADDR_PL_GAUGE_CALC = 0x001E8CE0u,
            ADDR_GET_PL_ID = 0x001EA8A0u,
            ADDR_BASARA_DAMA_LV_UP = 0x001EB3A0u,
            ADDR_BASARA_DAMA_LV_UP_SUB = 0x001EB3F8u,
            ADDR_CK_SUPER_ARMOR = 0x001F7FF8u,
            ADDR_DEL_ATK_EFFECT = 0x001F87D8u,
            ADDR_BASARA_DAMA_START_CHECK = 0x001F8D48u,
            ADDR_SP_ADD = 0x001F9848u,
            ADDR_PL_SE_REQ_3D = 0x001FAED8u,
            ADDR_PL_SP_COMBO_START = 0x001FC408u,
            ADDR_SND_SE_REQ_3D = 0x00218468u,
            ADDR_PLAY_VOICE = 0x00237608u,
            ADDR_ALLOC_FILENAME = 0x003C35A0u,
            ADDR_GLOBAL_C_GAME = 0x004DEF80u,
            ADDR_GLOBAL_C_SND_SE = 0x0052E8E0u,
            ADDR_GLOBAL_C_VOICE = 0x0052FDA8u,
            ADDR_GLOBAL_C_MEMORY = 0x0055A7C0u,
            ADDR_GLOBAL_CSE_BANKS = 0x00562940u
        };

        // Verified static save-data addresses in SLPM_668.48 (cGame @ 0x004DEF80).
        enum Save_Address : uint32_t
        {
            SAVE_PLAYER_BASE = 0x004F1CA0u,
            SAVE_PLAYER_STRIDE = 0x159Cu,
            SAVE_PLAYER_COUNT = 30u,
            SAVE_GAME_BASE = 0x0051A4E8u,
            SAVE_GALLERY_BASE = 0x0051A648u,
            SAVE_STAGE_BASE = 0x0051A74Cu,
            SAVE_STAGE_STRIDE = 0x40u,
            SAVE_STAGE_COUNT = 79u
        };

        // Verified cPl action state IDs (cPl + 0x4E5, r0_move jump table @ 0x003D1540).
        enum Action_Id : uint8_t
        {
            ACTION_WAIT = 0u,
            ACTION_GUARD_LOOP = 2u,
            ACTION_TAME = 14u,
            ACTION_PROVOKE = 15u,
            ACTION_RYUHA_MIN = 21u,
            ACTION_RYUHA_MAX = 30u,
            ACTION_SP_COMBO = 31u,
            ACTION_BASARA_DAMA = 34u,
            ACTION_DIE_PROC = 45u,
            ACTION_FLY_DIE_PROC = 46u,
            ACTION_EVENT = 47u
        };

        // Verified cPl struct field offsets.
        enum Player_Offset : uint32_t
        {
            OFF_MOT_PACK = 0x1C8u,
            OFF_SEQ_PACK = 0x1CCu,
            OFF_RNO1 = 0x4E5u,
            OFF_RNO2 = 0x4E6u,
            OFF_FLAGS_4F0 = 0x4F0u,
            OFF_HP = 0x4F8u,
            OFF_HP_MAX = 0x564u,
            OFF_POISE_TIMER = 0x670u,
            OFF_STATUS_7A0 = 0x7A0u,
            OFF_STATUS_7A8 = 0x7A8u,
            OFF_TAME_TIMER = 0x7FCu,
            OFF_RYUHA_SLOT = 0x88Au,
            OFF_RYUHA_LAST_SLOT = 0x88Cu,
            OFF_PAD_BUF_8A4 = 0x8A4u,
            OFF_PAD_BUF_8A8 = 0x8A8u,
            OFF_PAD_BUF_8AC = 0x8ACu,
            OFF_PAD_TRIG = 0x8B8u,
            OFF_BASARA_CUR = 0x9B4u,
            OFF_BASARA_MAX = 0x9BCu,
            OFF_BASARA_EXT_MAX = 0x9C0u,
            OFF_BASARA_EXT_CUR = 0x9C4u,
            OFF_PL_ID = 0xA36u,
            OFF_DRIVE_CUR = 0xA3Du,
            OFF_DRIVE_MAX = 0xA3Eu,
            OFF_DRIVE_TIMER = 0xA40u
        };

        constexpr uint32_t OFF_ROOM_BOSS_SE_BANK = 0xC4Cu;
        constexpr uint32_t MAX_CSE_BANK_SLOTS = 64u;
        constexpr uint32_t FLAG_PLAYER_MASK = 0x00000003u;
        constexpr uint32_t FLAG_DEAD_4F0 = 0x00000100u;
        constexpr uint32_t FLAG_DEAD_7A8 = 0x20000000u;
        constexpr uint32_t FLAG_AIRBORNE_7A8 = 0x00000200u;
        constexpr uint32_t FLAG_DRIVE_ACTIVE_7A8 = 0x00800000u;
        constexpr uint32_t FLAG_SP_LOCK_7A0 = 0x00001000u;
        constexpr uint32_t FLAG_SP_LOCK_7A8 = 0x00001040u;
        constexpr uint32_t FLAG_SUPER_ARMOR_7A0 = 0x00040000u;
        constexpr uint32_t PAD_BUF_SKILL_BIT = 0x00000001u;
        constexpr uint32_t PAD_BUF_BASARA_BIT = 0x00000020u;
        constexpr uint32_t PAD_MASK_SKILL = 0x00000010u;
        constexpr uint32_t PAD_MASK_BASARA = 0x00000020u;

        // Verified Capcom red-HP threshold (cPl::ck_Moribund @ 0x001FB9A8: HP <= 5000).
        constexpr int32_t RED_HP_THRESHOLD = 5000;
        constexpr int32_t AUTO_SP_LOW_HP_RATE = 10;   // Steady recovery at HP <= 45%
        constexpr int32_t AUTO_SP_RED_HP_BONUS = 15;  // Added on top of vanilla +15 SP/f -> 30 SP/f total

        constexpr uint32_t MAGIC_PMK = 0x006B6D70u;  // "pmk\0"
        constexpr uint32_t MAGIC_PKMT = 0x744D6B70u; // "pkMt"
        constexpr uint32_t MAGIC_PKSQ = 0x71536B70u; // "pkSq"
        constexpr uint32_t MAGIC_MTN = 0x6E744D23u;  // "#Mtn"
        constexpr uint32_t BOSS_MOT_FID_BASE = 728u;
        constexpr uint32_t TAME_MOT_SLOT = 97u;
        constexpr uint32_t SYNTH_PACK_SLOTS = 98u;
        constexpr uint32_t SYNTH_PACK_BYTES = 8u + SYNTH_PACK_SLOTS * 4u; // 400 bytes (16-byte aligned)

        constexpr uint32_t VOICE_CATEGORY_DRIVE = 7u;
        constexpr uint32_t VOICE_CATEGORY_PROVOKE = 8u;
        constexpr uint32_t VOICE_FORCE_PRIORITY_FLAG = 0x08u;
        constexpr uint32_t BOSS_TAME_SE_OFFSET = 239u;
        constexpr uint32_t CHARGE_AURA_HUM_BANK = 7u;
        constexpr uint32_t CHARGE_AURA_HUM_SE = 189u;
        constexpr std::array<uint32_t, 5> SPU2_CHARGE_SHOUTS = {66u, 67u, 41u, 42u, 43u};

        constexpr uint32_t GUEST_RAM_LIMIT = 0x02000000u;
        constexpr uint32_t GUEST_SENTINEL_RA = 0x00000004u;
        constexpr uint32_t MAX_MONEY = 9999999u;
        constexpr uint32_t MAX_CHAR_EXP = 999999u;
        constexpr const char *CONFIG_FILENAME = "boss_mod.ini";

        struct Player_Mod_State
        {
            bool is_custom_charging = false;
            bool charge_initialized = false;
            bool bypass_charge_once = false;
            bool extreme_circle_taunt_req = false;
            bool drive_granted_for_full_bar = false;
            bool drive_basara_drained_this_activation = false;
            bool prev_drive_active = false;
            uint8_t pending_action_rno1 = 0u;
            uint8_t pending_ryuha_slot = 0u;
            uint8_t bypass_action_rno1 = 0u;
            uint8_t prev_rno1 = 0u;
            int32_t prev_basara_ext_cur = 0;
            uint32_t shout_toggle = 0u;
        };

        struct Boss_Motion_Cache_Entry
        {
            uint32_t syn_mot_pack = 0u;
            uint32_t syn_seq_pack = 0u;
            uint32_t mtn_guest_ptr = 0u;
            uint8_t mtn_bone_count = 0u;
            bool load_failed = false;
        };

        std::atomic<bool> g_basara_full_grants_drive{true};
        std::atomic<bool> g_boss_charge_enabled{true};
        std::atomic<bool> g_hyper_armor_enabled{true};
        std::atomic<bool> g_unlock_all_enabled{true};
        std::atomic<int> g_boss_difficulty{DIFF_NORMAL};
        std::atomic<int> g_charge_duration_frames{30};
        std::atomic<int> g_voice_mode{VOICE_MODE_ADX_AND_SPU2};
        std::atomic<uint32_t> g_activation_seq{1u};

        std::atomic<uint32_t> g_drive_grants_count{0u};
        std::atomic<uint32_t> g_boss_charges_count{0u};
        std::atomic<uint32_t> g_boss_mot_loaded_count{0u};
        std::atomic<uint32_t> g_native_boss_se_count{0u};
        std::atomic<uint32_t> g_unlock_all_applied_count{0u};
        std::atomic<uint32_t> g_hooked_count{0u};

        thread_local bool t_in_mod_basara_drive_grant = false;

        std::mutex g_state_mutex;
        std::unordered_map<uint32_t, Player_Mod_State> g_player_states;
        std::unordered_map<uint64_t, Boss_Motion_Cache_Entry> g_boss_motion_cache;
        std::filesystem::path g_linkdata_afs_path;

        // Hooked originals.
        PS2Runtime::RecompiledFunction g_orig_game_r1_title = nullptr;
        PS2Runtime::RecompiledFunction g_orig_game_r1_player_select = nullptr;
        PS2Runtime::RecompiledFunction g_orig_set_save_from_card = nullptr;
        PS2Runtime::RecompiledFunction g_orig_r0_move = nullptr;
        PS2Runtime::RecompiledFunction g_orig_sub_move = nullptr;
        PS2Runtime::RecompiledFunction g_orig_r1_tame = nullptr;
        PS2Runtime::RecompiledFunction g_orig_pl_gauge_calc = nullptr;
        PS2Runtime::RecompiledFunction g_orig_basara_dama_lv_up = nullptr;
        PS2Runtime::RecompiledFunction g_orig_basara_dama_lv_up_sub = nullptr;
        PS2Runtime::RecompiledFunction g_orig_ck_super_armor = nullptr;
        PS2Runtime::RecompiledFunction g_orig_basara_dama_start_check = nullptr;
        PS2Runtime::RecompiledFunction g_orig_sp_add = nullptr;
        PS2Runtime::RecompiledFunction g_orig_pl_sp_combo_start = nullptr;

        // Pure static helpers (never replaced, only invoked by our hooks).
        PS2Runtime::RecompiledFunction g_fn_get_p_room = nullptr;
        PS2Runtime::RecompiledFunction g_fn_mem_alloc = nullptr;
        PS2Runtime::RecompiledFunction g_fn_mtn_offset_to_phys = nullptr;
        PS2Runtime::RecompiledFunction g_fn_get_pl_id = nullptr;
        PS2Runtime::RecompiledFunction g_fn_del_atk_effect = nullptr;
        PS2Runtime::RecompiledFunction g_fn_pl_se_req_3d = nullptr;
        PS2Runtime::RecompiledFunction g_fn_snd_se_req_3d = nullptr;
        PS2Runtime::RecompiledFunction g_fn_play_voice = nullptr;

        inline uint32_t align_up_16(uint32_t n)
        {
            return (n + 15u) & ~15u;
        }

        inline bool is_valid_guest_ptr(uint32_t addr, uint32_t span = 0xB00u)
        {
            const uint32_t phys = addr & PS2_RAM_MASK;
            return phys >= 0x00100000u && (phys + span) <= GUEST_RAM_LIMIT;
        }

        inline uint8_t read_u8(const uint8_t *rdram, uint32_t addr)
        {
            return rdram[addr & PS2_RAM_MASK];
        }

        inline uint16_t read_u16(const uint8_t *rdram, uint32_t addr)
        {
            uint16_t v = 0u;
            std::memcpy(&v, rdram + (addr & PS2_RAM_MASK), sizeof(v));
            return v;
        }

        inline uint32_t read_u32(const uint8_t *rdram, uint32_t addr)
        {
            uint32_t v = 0u;
            std::memcpy(&v, rdram + (addr & PS2_RAM_MASK), sizeof(v));
            return v;
        }

        inline int32_t read_s32(const uint8_t *rdram, uint32_t addr)
        {
            int32_t v = 0;
            std::memcpy(&v, rdram + (addr & PS2_RAM_MASK), sizeof(v));
            return v;
        }

        inline void write_u8(uint8_t *rdram, uint32_t addr, uint8_t v)
        {
            rdram[addr & PS2_RAM_MASK] = v;
        }

        inline void write_u16(uint8_t *rdram, uint32_t addr, uint16_t v)
        {
            std::memcpy(rdram + (addr & PS2_RAM_MASK), &v, sizeof(v));
        }

        inline void write_u32(uint8_t *rdram, uint32_t addr, uint32_t v)
        {
            std::memcpy(rdram + (addr & PS2_RAM_MASK), &v, sizeof(v));
        }

        inline uint16_t read_le16(const uint8_t *p)
        {
            uint16_t v = 0u;
            std::memcpy(&v, p, sizeof(v));
            return v;
        }

        inline uint32_t read_le32(const uint8_t *p)
        {
            uint32_t v = 0u;
            std::memcpy(&v, p, sizeof(v));
            return v;
        }

        inline bool is_human_player(const uint8_t *rdram, uint32_t pl_addr)
        {
            if (!rdram || !is_valid_guest_ptr(pl_addr))
                return false;

            const uint32_t flags_4f0 = read_u32(rdram, pl_addr + OFF_FLAGS_4F0);
            return (flags_4f0 & FLAG_PLAYER_MASK) != 0u;
        }

        inline bool is_player_dead(const uint8_t *rdram, uint32_t pl_addr)
        {
            const uint32_t flags_4f0 = read_u32(rdram, pl_addr + OFF_FLAGS_4F0);
            const uint32_t flags_7a8 = read_u32(rdram, pl_addr + OFF_STATUS_7A8);
            return ((flags_4f0 & FLAG_DEAD_4F0) != 0u) || ((flags_7a8 & FLAG_DEAD_7A8) != 0u);
        }

        inline bool is_airborne(const uint8_t *rdram, uint32_t pl_addr)
        {
            return (read_u32(rdram, pl_addr + OFF_STATUS_7A8) & FLAG_AIRBORNE_7A8) != 0u;
        }

        inline bool is_unique_skill_rno(uint8_t rno1)
        {
            return rno1 >= ACTION_RYUHA_MIN && rno1 <= ACTION_RYUHA_MAX;
        }

        inline bool is_boss_charge_target_rno(uint8_t rno1)
        {
            return is_unique_skill_rno(rno1) || rno1 == ACTION_SP_COMBO;
        }

        inline int active_difficulty()
        {
            return std::clamp(g_boss_difficulty.load(std::memory_order_relaxed),
                              static_cast<int>(DIFF_EASY),
                              static_cast<int>(DIFF_EXTREME));
        }

        inline uint8_t get_drive_stock_cap_for_diff(int diff)
        {
            return (diff == DIFF_EASY) ? 3u : 1u;
        }

        inline bool is_kill_drive_blocked(int diff)
        {
            return is_boss_mod_active() && (diff == DIFF_HARD || diff == DIFF_EXTREME);
        }

        inline void set_reg_u32(R5900Context *ctx, int reg, uint32_t val)
        {
            SET_GPR_S32(ctx, reg, static_cast<int32_t>(val));
        }

        PS2Runtime::RecompiledFunction lookup_orig_fn(uint32_t pc)
        {
            if (g_ps2RecompiledFunctionTableSlotCount == 0u)
                return nullptr;
            if (pc < g_ps2RecompiledFunctionTableBase || pc >= g_ps2RecompiledFunctionTableEnd)
                return nullptr;

            const uint32_t slot = (pc - g_ps2RecompiledFunctionTableBase) >> 2u;
            if (slot >= g_ps2RecompiledFunctionTableSlotCount)
                return nullptr;

            return g_ps2RecompiledFunctionTable[slot];
        }

        // Safely invokes a pure static AOT helper in SLPM_668.48, returning $v0 without disturbing caller registers.
        uint32_t call_guest_helper_ret(uint8_t *rdram,
                                       R5900Context *ctx,
                                       PS2Runtime *runtime,
                                       PS2Runtime::RecompiledFunction fn,
                                       uint32_t fn_pc,
                                       uint32_t a0,
                                       uint32_t a1 = 0u,
                                       uint32_t a2 = 0u,
                                       uint32_t a3 = 0u,
                                       uint32_t t0 = 0u,
                                       uint32_t t1 = 0u,
                                       uint32_t t2 = 0u,
                                       uint32_t t3 = 0u)
        {
            if (!fn || !rdram || !ctx || !runtime)
                return 0u;

            const R5900Context saved_ctx = *ctx;
            set_reg_u32(ctx, 4, a0);
            set_reg_u32(ctx, 5, a1);
            set_reg_u32(ctx, 6, a2);
            set_reg_u32(ctx, 7, a3);
            set_reg_u32(ctx, 8, t0);
            set_reg_u32(ctx, 9, t1);
            set_reg_u32(ctx, 10, t2);
            set_reg_u32(ctx, 11, t3);
            set_reg_u32(ctx, 31, GUEST_SENTINEL_RA);
            ctx->pc = fn_pc;
            fn(rdram, ctx, runtime);
            const uint32_t ret = GPR_U32(ctx, 2);
            *ctx = saved_ctx;
            return ret;
        }

        Player_Mod_State &get_player_state_locked(uint32_t pl_addr)
        {
            return g_player_states[pl_addr & PS2_RAM_MASK];
        }

        void clear_custom_charge_locked(Player_Mod_State &st)
        {
            st.is_custom_charging = false;
            st.charge_initialized = false;
            st.pending_action_rno1 = 0u;
            st.pending_ryuha_slot = 0u;
        }

        void suppress_skill_input_during_charge(uint8_t *rdram, uint32_t pl_addr)
        {
            const uint32_t buf_8a4 = read_u32(rdram, pl_addr + OFF_PAD_BUF_8A4);
            if ((buf_8a4 & PAD_BUF_SKILL_BIT) != 0u)
                write_u32(rdram, pl_addr + OFF_PAD_BUF_8A4, buf_8a4 & ~PAD_BUF_SKILL_BIT);

            const uint32_t trig_8b8 = read_u32(rdram, pl_addr + OFF_PAD_TRIG);
            if ((trig_8b8 & PAD_MASK_SKILL) != 0u)
                write_u32(rdram, pl_addr + OFF_PAD_TRIG, trig_8b8 & ~PAD_MASK_SKILL);
        }

        void suppress_basara_art_inputs(uint8_t *rdram, uint32_t pl_addr)
        {
            const uint32_t b8a4 = read_u32(rdram, pl_addr + OFF_PAD_BUF_8A4);
            if ((b8a4 & PAD_BUF_BASARA_BIT) != 0u)
                write_u32(rdram, pl_addr + OFF_PAD_BUF_8A4, b8a4 & ~PAD_BUF_BASARA_BIT);

            const uint32_t b8a8 = read_u32(rdram, pl_addr + OFF_PAD_BUF_8A8);
            if ((b8a8 & PAD_BUF_BASARA_BIT) != 0u)
                write_u32(rdram, pl_addr + OFF_PAD_BUF_8A8, b8a8 & ~PAD_BUF_BASARA_BIT);

            const uint32_t b8ac = read_u32(rdram, pl_addr + OFF_PAD_BUF_8AC);
            if ((b8ac & PAD_BUF_BASARA_BIT) != 0u)
                write_u32(rdram, pl_addr + OFF_PAD_BUF_8AC, b8ac & ~PAD_BUF_BASARA_BIT);

            const uint32_t trig = read_u32(rdram, pl_addr + OFF_PAD_TRIG);
            if ((trig & PAD_MASK_BASARA) != 0u)
                write_u32(rdram, pl_addr + OFF_PAD_TRIG, trig & ~PAD_MASK_BASARA);
        }

        void enforce_drive_stock_cap(uint8_t *rdram, uint32_t pl_addr)
        {
            const uint8_t target_cap = is_boss_mod_active()
                                           ? get_drive_stock_cap_for_diff(active_difficulty())
                                           : 3u;
            if (read_u8(rdram, pl_addr + OFF_DRIVE_MAX) != target_cap)
                write_u8(rdram, pl_addr + OFF_DRIVE_MAX, target_cap);

            const uint8_t cur_drive = read_u8(rdram, pl_addr + OFF_DRIVE_CUR);
            if (cur_drive > target_cap)
                write_u8(rdram, pl_addr + OFF_DRIVE_CUR, target_cap);
        }

        bool grant_drive_from_full_basara(uint8_t *rdram,
                                          R5900Context *ctx,
                                          PS2Runtime *runtime,
                                          uint32_t pl_addr)
        {
            enforce_drive_stock_cap(rdram, pl_addr);

            const uint8_t before_drive = read_u8(rdram, pl_addr + OFF_DRIVE_CUR);
            const uint8_t max_drive = read_u8(rdram, pl_addr + OFF_DRIVE_MAX);
            if (before_drive >= max_drive)
                return true;

            if (g_orig_basara_dama_lv_up)
            {
                t_in_mod_basara_drive_grant = true;
                call_guest_helper_ret(rdram, ctx, runtime,
                                      g_orig_basara_dama_lv_up, ADDR_BASARA_DAMA_LV_UP,
                                      pl_addr, 1u);
                t_in_mod_basara_drive_grant = false;
            }

            // Guarantee the stock increment even if BasaraDamaLvUp unwound or skipped while alive.
            if (read_u8(rdram, pl_addr + OFF_DRIVE_CUR) <= before_drive &&
                !is_player_dead(rdram, pl_addr) &&
                read_u8(rdram, pl_addr + OFF_RNO1) != ACTION_EVENT)
            {
                const uint8_t next_drive = static_cast<uint8_t>(std::min<uint32_t>(before_drive + 1u, max_drive));
                write_u8(rdram, pl_addr + OFF_DRIVE_CUR, next_drive);
            }

            enforce_drive_stock_cap(rdram, pl_addr);
            if (read_u8(rdram, pl_addr + OFF_DRIVE_CUR) > before_drive)
            {
                g_drive_grants_count.fetch_add(1u, std::memory_order_relaxed);
                return true;
            }
            return false;
        }

        void add_basara_sp_with_drive_check(uint8_t *rdram,
                                            R5900Context *ctx,
                                            PS2Runtime *runtime,
                                            uint32_t pl_addr,
                                            int32_t add_sp)
        {
            if (add_sp <= 0 || !g_orig_sp_add)
                return;

            const int32_t before_basara = read_s32(rdram, pl_addr + OFF_BASARA_CUR);
            const int32_t max_basara = read_s32(rdram, pl_addr + OFF_BASARA_MAX);
            const int32_t before_ext = read_s32(rdram, pl_addr + OFF_BASARA_EXT_CUR);
            if (max_basara <= 0 || before_basara >= max_basara)
                return;

            call_guest_helper_ret(rdram, ctx, runtime,
                                  g_orig_sp_add, ADDR_SP_ADD,
                                  pl_addr, static_cast<uint32_t>(add_sp));

            const int32_t after_basara = read_s32(rdram, pl_addr + OFF_BASARA_CUR);
            const int32_t after_ext = read_s32(rdram, pl_addr + OFF_BASARA_EXT_CUR);
            const bool filled_bar = (before_basara < max_basara && after_basara >= max_basara) ||
                                    (after_ext > before_ext);
            if (g_basara_full_grants_drive.load(std::memory_order_relaxed) && filled_bar)
            {
                const bool granted = grant_drive_from_full_basara(rdram, ctx, runtime, pl_addr);
                std::lock_guard<std::mutex> lock(g_state_mutex);
                Player_Mod_State &st = get_player_state_locked(pl_addr);
                st.prev_basara_ext_cur = after_ext;
                if (granted && after_basara >= max_basara)
                    st.drive_granted_for_full_bar = true;
            }
        }

        std::string to_upper_ascii(std::string s)
        {
            for (char &ch : s)
                ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
            return s;
        }

        std::filesystem::path resolve_linkdata_afs_path()
        {
            {
                std::lock_guard<std::mutex> lock(g_state_mutex);
                if (!g_linkdata_afs_path.empty())
                    return g_linkdata_afs_path;
            }

            const ps2_stubs::CdDebugSnapshot snap = ps2_stubs::getCdDebugSnapshot();
            std::filesystem::path found;

            for (const ps2_stubs::CdDebugFileEntry &entry : snap.files)
            {
                const std::string key_up = to_upper_ascii(entry.key);
                const std::string fn_up = to_upper_ascii(entry.hostPath.filename().string());
                if (key_up.find("LINKDATA.AFS") != std::string::npos || fn_up == "LINKDATA.AFS")
                {
                    found = entry.hostPath;
                    break;
                }
            }

            if (found.empty() && !snap.cdRoot.empty())
            {
                const std::filesystem::path candidate = snap.cdRoot / "LINKDATA" / "LINKDATA.AFS";
                std::error_code ec;
                if (std::filesystem::exists(candidate, ec))
                    found = candidate;
            }

            if (!found.empty())
            {
                std::lock_guard<std::mutex> lock(g_state_mutex);
                g_linkdata_afs_path = found;
            }
            return found;
        }

        // Extracts a single sub-chunk (slot 97) from a "pkMt" or "pkSq" pack inside LINKDATA.AFS.
        bool extract_pack_slot_97(const std::filesystem::path &afs_path,
                                  uint64_t pack_file_offset,
                                  uint32_t pack_size,
                                  uint32_t expected_magic,
                                  std::vector<uint8_t> &chunk_out)
        {
            chunk_out.clear();
            if (pack_size < 16u)
                return false;

            uint8_t hdr[8]{};
            if (!ps2x::io_cache::readHostRangeCached(afs_path, pack_file_offset, hdr, sizeof(hdr)))
                return false;
            if (read_le32(hdr) != expected_magic)
                return false;

            const uint16_t slot_count = read_le16(hdr + 4);
            if (slot_count <= TAME_MOT_SLOT)
                return false;

            const uint32_t table_bytes = static_cast<uint32_t>(slot_count) * 4u;
            if (8u + table_bytes > pack_size)
                return false;

            std::vector<uint8_t> table_buf(table_bytes);
            if (!ps2x::io_cache::readHostRangeCached(afs_path, pack_file_offset + 8u, table_buf.data(), table_bytes))
                return false;

            const uint32_t slot_rel = read_le32(table_buf.data() + TAME_MOT_SLOT * 4u);
            if (slot_rel == 0u || slot_rel >= pack_size)
                return false;

            uint32_t next_rel = pack_size;
            for (uint16_t i = 0u; i < slot_count; ++i)
            {
                const uint32_t off = read_le32(table_buf.data() + static_cast<uint32_t>(i) * 4u);
                if (off > slot_rel && off < next_rel)
                    next_rel = off;
            }

            const uint32_t chunk_size = next_rel - slot_rel;
            if (chunk_size < 16u || chunk_size > 0x40000u)
                return false;

            chunk_out.resize(chunk_size);
            if (!ps2x::io_cache::readHostRangeCached(afs_path, pack_file_offset + slot_rel, chunk_out.data(), chunk_size))
            {
                chunk_out.clear();
                return false;
            }
            return true;
        }

        bool is_cached_boss_motion_valid(const uint8_t *rdram, const Boss_Motion_Cache_Entry &entry)
        {
            if (entry.syn_mot_pack == 0u || entry.mtn_guest_ptr == 0u)
                return false;
            if (!is_valid_guest_ptr(entry.syn_mot_pack, SYNTH_PACK_BYTES))
                return false;
            if (!is_valid_guest_ptr(entry.mtn_guest_ptr, 16u))
                return false;
            if (read_u32(rdram, entry.syn_mot_pack) != MAGIC_PKMT)
                return false;
            if (read_u32(rdram, entry.mtn_guest_ptr) != MAGIC_MTN)
                return false;
            if (read_u32(rdram, entry.syn_mot_pack + 8u + TAME_MOT_SLOT * 4u) != entry.mtn_guest_ptr)
                return false;
            if (entry.syn_seq_pack != 0u)
            {
                if (!is_valid_guest_ptr(entry.syn_seq_pack, SYNTH_PACK_BYTES))
                    return false;
                if (read_u32(rdram, entry.syn_seq_pack) != MAGIC_PKSQ)
                    return false;
            }
            return true;
        }

        // Force-loads the character's NPC boss charge motion (motNo=97, optional seqNo=97) from LINKDATA.AFS
        // into the active stage heap via cMemory::alloc and relocates it with MtnOffsetToPhysicalAddress.
        bool ensure_boss_charge_motion_loaded(uint8_t *rdram,
                                              R5900Context *ctx,
                                              PS2Runtime *runtime,
                                              uint32_t pl_addr,
                                              uint32_t orig_mot_pack,
                                              uint32_t &syn_mot_pack_out,
                                              uint32_t &syn_seq_pack_out)
        {
            syn_mot_pack_out = 0u;
            syn_seq_pack_out = 0u;

            if (!g_fn_mem_alloc || !g_fn_mtn_offset_to_phys)
                return false;
            if (!is_valid_guest_ptr(orig_mot_pack, 16u))
                return false;

            const uint32_t raw_pl_id = read_u16(rdram, pl_addr + OFF_PL_ID);
            if (raw_pl_id >= 32u)
                return false;

            // Validate current player skeleton bone count to prevent bone mismatch (e.g. horse / special rig).
            uint8_t player_bone_count = 0u;
            const uint32_t orig_slot0 = read_u32(rdram, orig_mot_pack + 8u);
            if (is_valid_guest_ptr(orig_slot0, 16u) && read_u32(rdram, orig_slot0) == MAGIC_MTN)
                player_bone_count = read_u8(rdram, orig_slot0 + 4u);

            const uint64_t cache_key = (static_cast<uint64_t>(orig_mot_pack & PS2_RAM_MASK) << 8u) |
                                       static_cast<uint64_t>(raw_pl_id & 0xFFu);
            {
                std::lock_guard<std::mutex> lock(g_state_mutex);
                auto it = g_boss_motion_cache.find(cache_key);
                if (it != g_boss_motion_cache.end())
                {
                    if (it->second.load_failed)
                        return false;
                    if (is_cached_boss_motion_valid(rdram, it->second))
                    {
                        if (player_bone_count != 0u && it->second.mtn_bone_count != player_bone_count)
                            return false;
                        syn_mot_pack_out = it->second.syn_mot_pack;
                        syn_seq_pack_out = it->second.syn_seq_pack;
                        return true;
                    }
                    g_boss_motion_cache.erase(it);
                }
            }

            const std::filesystem::path afs_path = resolve_linkdata_afs_path();
            if (afs_path.empty())
                return false;

            // PlId 21 maps to 11 in Capcom's enemy/player motion tables.
            const uint32_t mapped_pl_id = (raw_pl_id == 21u) ? 11u : raw_pl_id;
            const uint32_t fid = BOSS_MOT_FID_BASE + mapped_pl_id;

            uint64_t afs_off = 0u;
            uint32_t afs_sz = 0u;
            if (!ps2x::io_cache::getAfsSubfileRange(afs_path, fid, afs_off, afs_sz) || afs_sz < 0x20u)
                return false;

            uint8_t pmk_hdr[0x20]{};
            if (!ps2x::io_cache::readHostRangeCached(afs_path, afs_off, pmk_hdr, sizeof(pmk_hdr)))
                return false;
            if (read_le32(pmk_hdr) != MAGIC_PMK)
                return false;

            const uint32_t mtn_pack_off = read_le32(pmk_hdr + 0x04);
            const uint32_t mtn_pack_sz = read_le32(pmk_hdr + 0x08);
            const uint32_t seq_pack_off = read_le32(pmk_hdr + 0x10);
            const uint32_t seq_pack_sz = read_le32(pmk_hdr + 0x14);

            if (mtn_pack_off == 0u || mtn_pack_off + mtn_pack_sz > afs_sz)
                return false;

            std::vector<uint8_t> mtn_chunk;
            if (!extract_pack_slot_97(afs_path, afs_off + mtn_pack_off, mtn_pack_sz, MAGIC_PKMT, mtn_chunk))
                return false;
            if (mtn_chunk.size() < 16u || read_le32(mtn_chunk.data()) != MAGIC_MTN)
                return false;

            const uint8_t boss_bone_count = mtn_chunk[4];
            if (player_bone_count != 0u && boss_bone_count != player_bone_count)
                return false;

            std::vector<uint8_t> seq_chunk;
            if (seq_pack_off != 0u && seq_pack_off + seq_pack_sz <= afs_sz)
                extract_pack_slot_97(afs_path, afs_off + seq_pack_off, seq_pack_sz, MAGIC_PKSQ, seq_chunk);

            const uint32_t mtn_aligned = align_up_16(static_cast<uint32_t>(mtn_chunk.size()));
            const bool has_seq = !seq_chunk.empty();
            const uint32_t seq_aligned = has_seq ? align_up_16(static_cast<uint32_t>(seq_chunk.size())) : 0u;
            const uint32_t total_alloc = SYNTH_PACK_BYTES + mtn_aligned +
                                         (has_seq ? (SYNTH_PACK_BYTES + seq_aligned) : 0u);

            // Stage player motion heap pool: pool 8 in gameMode == 4, pool 1 otherwise (per sub_00189220).
            const uint32_t game_mode = read_u32(rdram, ADDR_GLOBAL_C_GAME);
            const uint32_t heap_pool = (game_mode == 4u) ? 8u : 1u;

            const uint32_t guest_buf = call_guest_helper_ret(rdram, ctx, runtime,
                                                             g_fn_mem_alloc, ADDR_MEM_ALLOC,
                                                             ADDR_GLOBAL_C_MEMORY,
                                                             total_alloc,
                                                             heap_pool,
                                                             0u,
                                                             16u,
                                                             ADDR_ALLOC_FILENAME,
                                                             56u);
            if (!is_valid_guest_ptr(guest_buf, total_alloc))
            {
                std::cerr << "[basara_boss_mod] failed to allocate " << total_alloc
                          << " bytes for boss charge motion (pl_id=" << raw_pl_id << ")" << std::endl;
                return false;
            }

            const uint32_t syn_mot_addr = guest_buf;
            const uint32_t mtn_addr = syn_mot_addr + SYNTH_PACK_BYTES;
            const uint32_t syn_seq_addr = has_seq ? (mtn_addr + mtn_aligned) : 0u;
            const uint32_t seq_addr = has_seq ? (syn_seq_addr + SYNTH_PACK_BYTES) : 0u;

            // Populate synthetic relocated pkMt pack pointing slot 0 and slot 97 to our boss #Mtn.
            std::memset(rdram + (syn_mot_addr & PS2_RAM_MASK), 0, SYNTH_PACK_BYTES);
            write_u32(rdram, syn_mot_addr + 0u, MAGIC_PKMT);
            write_u8(rdram, syn_mot_addr + 4u, static_cast<uint8_t>(SYNTH_PACK_SLOTS));
            write_u8(rdram, syn_mot_addr + 5u, 0xFFu);
            write_u32(rdram, syn_mot_addr + 8u, mtn_addr);
            write_u32(rdram, syn_mot_addr + 8u + TAME_MOT_SLOT * 4u, mtn_addr);

            // Copy #Mtn and run Capcom's native MtnOffsetToPhysicalAddress relocator.
            std::memcpy(rdram + (mtn_addr & PS2_RAM_MASK), mtn_chunk.data(), mtn_chunk.size());
            call_guest_helper_ret(rdram, ctx, runtime,
                                  g_fn_mtn_offset_to_phys, ADDR_MTN_OFFSET_TO_PHYS,
                                  mtn_addr);

            // Optionally populate synthetic relocated pkSq pack for slot 97.
            if (has_seq)
            {
                std::memset(rdram + (syn_seq_addr & PS2_RAM_MASK), 0, SYNTH_PACK_BYTES);
                write_u32(rdram, syn_seq_addr + 0u, MAGIC_PKSQ);
                write_u8(rdram, syn_seq_addr + 4u, static_cast<uint8_t>(SYNTH_PACK_SLOTS));
                write_u8(rdram, syn_seq_addr + 5u, 0xFFu);
                write_u32(rdram, syn_seq_addr + 8u + TAME_MOT_SLOT * 4u, seq_addr);
                std::memcpy(rdram + (seq_addr & PS2_RAM_MASK), seq_chunk.data(), seq_chunk.size());
            }

            {
                std::lock_guard<std::mutex> lock(g_state_mutex);
                Boss_Motion_Cache_Entry entry{};
                entry.syn_mot_pack = syn_mot_addr;
                entry.syn_seq_pack = syn_seq_addr;
                entry.mtn_guest_ptr = mtn_addr;
                entry.mtn_bone_count = boss_bone_count;
                g_boss_motion_cache[cache_key] = entry;
            }

            g_boss_mot_loaded_count.fetch_add(1u, std::memory_order_relaxed);
            syn_mot_pack_out = syn_mot_addr;
            syn_seq_pack_out = syn_seq_addr;
            return true;
        }

        // Triggers authentic charge audio:
        // 1) Native stage boss SE (small integer CSE bank handle *(room + 0xC4C), se_id = pl_id + 239)
        // 2) Forced-priority ADX battle cry (using cPl::get_PlId for exact parity with r1_Provoke)
        // 3) Instant SPU2 player shout from always-loaded player bank 0
        void trigger_boss_charge_audio(uint8_t *rdram,
                                       R5900Context *ctx,
                                       PS2Runtime *runtime,
                                       uint32_t pl_addr,
                                       uint8_t pending_rno1,
                                       uint32_t shout_index)
        {
            const uint32_t raw_pl_id = read_u16(rdram, pl_addr + OFF_PL_ID);
            const uint32_t se_id = raw_pl_id + BOSS_TAME_SE_OFFSET;

            // 1. Native stage boss charge SE (EXACT match to cPl::r1_Tame @ 0x001E3154..0x001E3188).
            // *(room + 0xC4C) is a small integer CSE bank index (0..63) into g_cse_banks[] @ 0x00562940.
            if (g_fn_get_p_room && g_fn_snd_se_req_3d)
            {
                const uint32_t room_ptr = call_guest_helper_ret(rdram, ctx, runtime,
                                                                g_fn_get_p_room, ADDR_GET_P_ROOM,
                                                                ADDR_GLOBAL_C_GAME);
                if (is_valid_guest_ptr(room_ptr, OFF_ROOM_BOSS_SE_BANK + 4u))
                {
                    const uint32_t boss_se_bank = read_u32(rdram, room_ptr + OFF_ROOM_BOSS_SE_BANK);
                    if (boss_se_bank < MAX_CSE_BANK_SLOTS)
                    {
                        const uint32_t bank_desc = read_u32(rdram, ADDR_GLOBAL_CSE_BANKS + boss_se_bank * 4u);
                        if (is_valid_guest_ptr(bank_desc, 16u))
                        {
                            const uint32_t cue_count = read_u32(rdram, bank_desc + 0x0Cu);
                            if (se_id < cue_count)
                            {
                                call_guest_helper_ret(rdram, ctx, runtime,
                                                      g_fn_snd_se_req_3d, ADDR_SND_SE_REQ_3D,
                                                      ADDR_GLOBAL_C_SND_SE, boss_se_bank,
                                                      se_id, pl_addr,
                                                      0u, 0u, 0u, 0u);
                                g_native_boss_se_count.fetch_add(1u, std::memory_order_relaxed);
                            }
                        }
                    }
                }
            }

            // Ensure the charge aura energy SFX (bank 7, se 189) always plays cleanly on charge start.
            if (g_fn_pl_se_req_3d)
            {
                call_guest_helper_ret(rdram, ctx, runtime,
                                      g_fn_pl_se_req_3d, ADDR_PL_SE_REQ_3D,
                                      pl_addr, CHARGE_AURA_HUM_BANK, CHARGE_AURA_HUM_SE, pl_addr);
            }

            const int vmode = g_voice_mode.load(std::memory_order_relaxed);

            // 2. Character ADX battle cry (a3=0 bypasses busy-channel abort; t0=0x08 forces priority override).
            if ((vmode == VOICE_MODE_ADX_CRY || vmode == VOICE_MODE_ADX_AND_SPU2) && g_fn_play_voice)
            {
                const uint32_t voice_pl_id = g_fn_get_pl_id
                                                 ? call_guest_helper_ret(rdram, ctx, runtime,
                                                                         g_fn_get_pl_id, ADDR_GET_PL_ID, pl_addr)
                                                 : raw_pl_id;
                const uint32_t category = (pending_rno1 == ACTION_SP_COMBO || (shout_index & 1u) == 0u)
                                              ? VOICE_CATEGORY_DRIVE
                                              : VOICE_CATEGORY_PROVOKE;
                call_guest_helper_ret(rdram, ctx, runtime,
                                      g_fn_play_voice, ADDR_PLAY_VOICE,
                                      ADDR_GLOBAL_C_VOICE, voice_pl_id, category,
                                      0u, VOICE_FORCE_PRIORITY_FLAG, 100u);
            }

            // 3. Instant zero-latency SPU2 player shout from permanently loaded player SE bank 0.
            if ((vmode == VOICE_MODE_ADX_AND_SPU2 || vmode == VOICE_MODE_SPU2_ONLY) && g_fn_pl_se_req_3d)
            {
                const uint32_t shout_se = SPU2_CHARGE_SHOUTS[shout_index % SPU2_CHARGE_SHOUTS.size()];
                call_guest_helper_ret(rdram, ctx, runtime,
                                      g_fn_pl_se_req_3d, ADDR_PL_SE_REQ_3D,
                                      pl_addr, 0u, shout_se, pl_addr);
            }
        }

        // Fast sentinel check so Title/PlayerSelect hooks return in nanoseconds once unlocks are present.
        bool is_save_already_unlocked(const uint8_t *rdram)
        {
            if (!rdram)
                return true;

            const uint32_t first_pl = SAVE_PLAYER_BASE;
            const uint32_t last_pl = SAVE_PLAYER_BASE + (SAVE_PLAYER_COUNT - 1u) * SAVE_PLAYER_STRIDE;

            if (read_u8(rdram, first_pl + 0x0Cu) < 99u)
                return false;
            if (read_u8(rdram, last_pl + 0x0Cu) < 99u)
                return false;
            if ((read_u8(rdram, first_pl + 0x2Fu) & 0x7Fu) < 100u)
                return false;
            if (read_u8(rdram, SAVE_GAME_BASE + 0x135u) == 0u)
                return false;
            if (read_u8(rdram, SAVE_GAME_BASE + 0x142u) == 0u)
                return false;
            if ((read_u32(rdram, SAVE_GAME_BASE + 0x148u) & 0x3FFFFFFFu) != 0x3FFFFFFFu)
                return false;
            if ((read_u8(rdram, SAVE_GAME_BASE + 0x38u + 182u) & 0x7Fu) < 100u)
                return false;
            return true;
        }

        // Non-destructive full save unlock: never overwrites equipped weapon/armor/skills/costume/items.
        bool apply_unlock_all_internal(uint8_t *rdram)
        {
            if (!rdram)
                return false;

            // 1. All 30 playable characters (PLAYER_G_SAVE_DATA[0..29]).
            for (uint32_t idx = 0u; idx < SAVE_PLAYER_COUNT; ++idx)
            {
                const uint32_t base = SAVE_PLAYER_BASE + idx * SAVE_PLAYER_STRIDE;

                if (read_u32(rdram, base + 0x00u) < MAX_CHAR_EXP)
                    write_u32(rdram, base + 0x00u, MAX_CHAR_EXP);
                if (read_u8(rdram, base + 0x0Cu) < 99u)
                    write_u8(rdram, base + 0x0Cu, 99u);
                if (read_u8(rdram, base + 0x1Du) < 3u)
                    write_u8(rdram, base + 0x1Du, 3u);
                if (read_u8(rdram, base + 0x38u) < 5u)
                    write_u8(rdram, base + 0x38u, 5u);

                for (uint32_t t = 0u; t < 8u; ++t)
                {
                    if ((read_u8(rdram, base + 0x20u + t) & 0x7Fu) < 3u)
                        write_u8(rdram, base + 0x20u + t, 3u);
                }
                for (uint32_t w = 0u; w < 8u; ++w)
                {
                    if ((read_u8(rdram, base + 0x28u + w) & 0x7Fu) < 100u)
                        write_u8(rdram, base + 0x28u + w, 100u);
                }
                for (uint32_t a = 1u; a <= 3u; ++a)
                {
                    if ((read_u8(rdram, base + 0x30u + a) & 0x7Fu) < 100u)
                        write_u8(rdram, base + 0x30u + a, 100u);
                }
                if (read_u8(rdram, base + 0x3Cu) == 0u)
                    write_u8(rdram, base + 0x3Cu, 1u);
                if (read_u8(rdram, base + 0x3Du) == 0u)
                    write_u8(rdram, base + 0x3Du, 1u);
                if (read_u8(rdram, base + 0x48u) == 0u)
                    write_u8(rdram, base + 0x48u, 1u);
                if (read_u8(rdram, base + 0x49u) == 0u)
                    write_u8(rdram, base + 0x49u, 1u);
                if (read_u8(rdram, base + 0x4Au) == 0u)
                    write_u8(rdram, base + 0x4Au, 1u);
            }

            // 2. Global Game Save Data (GAME_G_SAVE_DATA @ 0x0051A4E8).
            if (read_u32(rdram, SAVE_GAME_BASE + 0x18u) < MAX_MONEY)
                write_u32(rdram, SAVE_GAME_BASE + 0x18u, MAX_MONEY);

            write_u32(rdram, SAVE_GAME_BASE + 0x28u, 0xFFFFFFFFu);
            write_u32(rdram, SAVE_GAME_BASE + 0x2Cu, read_u32(rdram, SAVE_GAME_BASE + 0x2Cu) | 0x0000007Fu);

            for (uint32_t item = 0u; item < 183u; ++item)
            {
                if ((read_u8(rdram, SAVE_GAME_BASE + 0x38u + item) & 0x7Fu) < 100u)
                    write_u8(rdram, SAVE_GAME_BASE + 0x38u + item, 100u);
            }

            write_u8(rdram, SAVE_GAME_BASE + 0x135u, 1u);
            write_u8(rdram, SAVE_GAME_BASE + 0x142u, 1u);
            write_u8(rdram, SAVE_GAME_BASE + 0x144u, 0xFFu);
            write_u8(rdram, SAVE_GAME_BASE + 0x145u, 1u);
            write_u32(rdram, SAVE_GAME_BASE + 0x148u,
                      read_u32(rdram, SAVE_GAME_BASE + 0x148u) | 0x3FFFFFFFu);

            // 3. Gallery Save Data (GALLERY_G_SAVE_DATA @ 0x0051A648).
            write_u32(rdram, SAVE_GALLERY_BASE + 0x00u, 0xFFFFFFFFu);
            write_u32(rdram, SAVE_GALLERY_BASE + 0x98u, 0xFFFFFFFFu);
            write_u32(rdram, SAVE_GALLERY_BASE + 0x9Cu, 0xFFFFFFFFu);
            write_u32(rdram, SAVE_GALLERY_BASE + 0xA0u,
                      read_u32(rdram, SAVE_GALLERY_BASE + 0xA0u) | 0x001FFFFFu);
            write_u32(rdram, SAVE_GALLERY_BASE + 0xD0u, 0xFFFFFFFFu);
            write_u32(rdram, SAVE_GALLERY_BASE + 0xD4u,
                      read_u32(rdram, SAVE_GALLERY_BASE + 0xD4u) | 0x0003FFFFu);
            write_u32(rdram, SAVE_GALLERY_BASE + 0xD8u,
                      read_u32(rdram, SAVE_GALLERY_BASE + 0xD8u) | 0x003FFFFFu);

            // 4. All 79 Stages marked cleared (STAGE_G_SAVE_DATA[0..78] + 0x30).
            for (uint32_t stg = 0u; stg < SAVE_STAGE_COUNT; ++stg)
            {
                const uint32_t clear_addr = SAVE_STAGE_BASE + stg * SAVE_STAGE_STRIDE + 0x30u;
                if (read_u8(rdram, clear_addr) == 0u)
                    write_u8(rdram, clear_addr, 1u);
            }

            g_unlock_all_applied_count.fetch_add(1u, std::memory_order_relaxed);
            return true;
        }

        // Hook 1: cGame::gameR1Title() @ 0x001AE290
        void hook_game_r1_title_0x1ae290(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (g_unlock_all_enabled.load(std::memory_order_relaxed) && !is_save_already_unlocked(rdram))
                apply_unlock_all_internal(rdram);

            if (g_orig_game_r1_title)
                g_orig_game_r1_title(rdram, ctx, runtime);
            else
                ctx->pc = GPR_U32(ctx, 31);
        }

        // Hook 2: cGame::gameR1PlayerSelect() @ 0x001AE398
        void hook_game_r1_player_select_0x1ae398(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (g_unlock_all_enabled.load(std::memory_order_relaxed) && !is_save_already_unlocked(rdram))
                apply_unlock_all_internal(rdram);

            if (g_orig_game_r1_player_select)
                g_orig_game_r1_player_select(rdram, ctx, runtime);
            else
                ctx->pc = GPR_U32(ctx, 31);
        }

        // Hook 3: cGame::set_SaveDataFromCard(void*) @ 0x001B2138
        void hook_set_save_from_card_0x1b2138(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (!g_orig_set_save_from_card)
            {
                ctx->pc = GPR_U32(ctx, 31);
                return;
            }

            const uint32_t orig_ra = GPR_U32(ctx, 31);
            g_orig_set_save_from_card(rdram, ctx, runtime);

            if (ctx->pc == orig_ra && g_unlock_all_enabled.load(std::memory_order_relaxed))
                apply_unlock_all_internal(rdram);
        }

        // Hook 4: cPl::BasaraDamaLvUp(u8) @ 0x001EB3A0
        // Gates kill-based Drive stock gains on Hard/Extreme and enforces per-difficulty max Drive stock cap.
        void hook_basara_dama_lv_up_0x1eb3a0(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t pl_addr = GPR_U32(ctx, 4);
            if (is_human_player(rdram, pl_addr))
            {
                const int diff = active_difficulty();
                if (!t_in_mod_basara_drive_grant && is_kill_drive_blocked(diff))
                {
                    ctx->pc = GPR_U32(ctx, 31);
                    return;
                }
                enforce_drive_stock_cap(rdram, pl_addr);
            }

            if (g_orig_basara_dama_lv_up)
                g_orig_basara_dama_lv_up(rdram, ctx, runtime);
            else
                ctx->pc = GPR_U32(ctx, 31);
        }

        // Hook 5: cPl::BasaraDamaLvUpSub(u8, bool) @ 0x001EB3F8
        void hook_basara_dama_lv_up_sub_0x1eb3f8(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t pl_addr = GPR_U32(ctx, 4);
            if (is_human_player(rdram, pl_addr))
            {
                const int diff = active_difficulty();
                if (!t_in_mod_basara_drive_grant && is_kill_drive_blocked(diff))
                {
                    ctx->pc = GPR_U32(ctx, 31);
                    return;
                }
                enforce_drive_stock_cap(rdram, pl_addr);
            }

            if (g_orig_basara_dama_lv_up_sub)
                g_orig_basara_dama_lv_up_sub(rdram, ctx, runtime);
            else
                ctx->pc = GPR_U32(ctx, 31);
        }

        // Hook 6: cPl::BasaraDamaStartCheck() @ 0x001F8D48
        // In Hard and Extreme, activating Battle Drive depletes Basara Gauge (mirroring NPC bosses).
        void hook_basara_dama_start_check_0x1f8d48(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (!g_orig_basara_dama_start_check)
            {
                ctx->pc = GPR_U32(ctx, 31);
                return;
            }

            const uint32_t orig_ra = GPR_U32(ctx, 31);
            const uint32_t pl_addr = GPR_U32(ctx, 4);
            const bool human = is_human_player(rdram, pl_addr);
            const uint8_t before_rno1 = human ? read_u8(rdram, pl_addr + OFF_RNO1) : 0u;

            if (human)
                enforce_drive_stock_cap(rdram, pl_addr);

            g_orig_basara_dama_start_check(rdram, ctx, runtime);

            if (!human || ctx->pc != orig_ra || !is_boss_mod_active())
                return;

            const uint8_t after_rno1 = read_u8(rdram, pl_addr + OFF_RNO1);
            if (before_rno1 != ACTION_BASARA_DAMA && after_rno1 == ACTION_BASARA_DAMA)
            {
                const int diff = active_difficulty();
                if (diff == DIFF_HARD || diff == DIFF_EXTREME)
                {
                    write_u32(rdram, pl_addr + OFF_BASARA_CUR, 0u);
                    write_u32(rdram, pl_addr + OFF_BASARA_EXT_CUR, 0u);
                    std::lock_guard<std::mutex> lock(g_state_mutex);
                    Player_Mod_State &st = get_player_state_locked(pl_addr);
                    st.drive_basara_drained_this_activation = true;
                    st.drive_granted_for_full_bar = false;
                    st.prev_basara_ext_cur = 0;
                }
            }
        }

        // Hook 7: cPl::plSpComboStartProc() @ 0x001FC408
        // In Hard, executing a Basara Art depletes stored (and active) Battle Drive.
        void hook_pl_sp_combo_start_0x1fc408(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t pl_addr = GPR_U32(ctx, 4);
            if (is_human_player(rdram, pl_addr) && is_boss_mod_active() && active_difficulty() == DIFF_HARD)
            {
                write_u8(rdram, pl_addr + OFF_DRIVE_CUR, 0u);
                if ((read_u32(rdram, pl_addr + OFF_STATUS_7A8) & FLAG_DRIVE_ACTIVE_7A8) != 0u)
                    write_u16(rdram, pl_addr + OFF_DRIVE_TIMER, 0u);
            }

            if (g_orig_pl_sp_combo_start)
                g_orig_pl_sp_combo_start(rdram, ctx, runtime);
            else
                ctx->pc = GPR_U32(ctx, 31);
        }

        // Hook 8: cPl::plGaugeCalc() @ 0x001E8CE0
        // In Hard and Extreme, starts steady Basara auto-recovery at HP <= 45% and doubles red-HP recovery speed.
        void hook_pl_gauge_calc_0x1e8ce0(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (!g_orig_pl_gauge_calc)
            {
                ctx->pc = GPR_U32(ctx, 31);
                return;
            }

            const uint32_t orig_ra = GPR_U32(ctx, 31);
            const uint32_t pl_addr = GPR_U32(ctx, 4);

            g_orig_pl_gauge_calc(rdram, ctx, runtime);

            if (ctx->pc != orig_ra || !is_boss_mod_active() || !is_human_player(rdram, pl_addr))
                return;

            const int diff = active_difficulty();
            if (diff != DIFF_HARD && diff != DIFF_EXTREME)
                return;

            if (is_player_dead(rdram, pl_addr))
                return;

            const uint8_t cur_rno1 = read_u8(rdram, pl_addr + OFF_RNO1);
            if (cur_rno1 == ACTION_EVENT || cur_rno1 == ACTION_SP_COMBO || cur_rno1 == ACTION_BASARA_DAMA)
                return;

            const uint32_t flags_7a0 = read_u32(rdram, pl_addr + OFF_STATUS_7A0);
            const uint32_t flags_7a8 = read_u32(rdram, pl_addr + OFF_STATUS_7A8);
            if ((flags_7a0 & FLAG_SP_LOCK_7A0) != 0u ||
                (flags_7a8 & (FLAG_SP_LOCK_7A8 | FLAG_DRIVE_ACTIVE_7A8)) != 0u)
            {
                return;
            }

            const int32_t cur_hp = read_s32(rdram, pl_addr + OFF_HP);
            const int32_t max_hp = read_s32(rdram, pl_addr + OFF_HP_MAX);
            if (cur_hp <= 0 || max_hp <= 0)
                return;

            if (cur_hp <= RED_HP_THRESHOLD)
            {
                add_basara_sp_with_drive_check(rdram, ctx, runtime, pl_addr, AUTO_SP_RED_HP_BONUS);
            }
            else if (static_cast<int64_t>(cur_hp) * 100 <= static_cast<int64_t>(max_hp) * 45)
            {
                add_basara_sp_with_drive_check(rdram, ctx, runtime, pl_addr, AUTO_SP_LOW_HP_RATE);
            }
        }

        // Hook 9: cPl::spAdd(int) @ 0x001F9848
        // Grants +1 Battle Drive stock on the rising edge when Basara Gauge becomes full, keeping Basara Gauge full.
        void hook_sp_add_0x1f9848(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (!g_orig_sp_add)
            {
                ctx->pc = GPR_U32(ctx, 31);
                return;
            }

            const uint32_t orig_ra = GPR_U32(ctx, 31);
            const uint32_t pl_addr = GPR_U32(ctx, 4);
            const bool track_human = g_basara_full_grants_drive.load(std::memory_order_relaxed) &&
                                     is_human_player(rdram, pl_addr) &&
                                     !is_player_dead(rdram, pl_addr);

            int32_t before_basara = 0;
            int32_t max_basara = 0;
            int32_t before_ext = 0;
            if (track_human)
            {
                before_basara = read_s32(rdram, pl_addr + OFF_BASARA_CUR);
                max_basara = read_s32(rdram, pl_addr + OFF_BASARA_MAX);
                before_ext = read_s32(rdram, pl_addr + OFF_BASARA_EXT_CUR);
            }

            g_orig_sp_add(rdram, ctx, runtime);

            if (!track_human || ctx->pc != orig_ra || max_basara <= 0)
                return;

            const int32_t after_basara = read_s32(rdram, pl_addr + OFF_BASARA_CUR);
            const int32_t after_ext = read_s32(rdram, pl_addr + OFF_BASARA_EXT_CUR);
            const bool filled_bar = (before_basara < max_basara && after_basara >= max_basara) ||
                                    (after_ext > before_ext);
            if (filled_bar)
            {
                const bool granted = grant_drive_from_full_basara(rdram, ctx, runtime, pl_addr);
                std::lock_guard<std::mutex> lock(g_state_mutex);
                Player_Mod_State &st = get_player_state_locked(pl_addr);
                st.prev_basara_ext_cur = after_ext;
                if (granted && after_basara >= max_basara)
                    st.drive_granted_for_full_bar = true;
            }
        }

        // Hook 10: cPl::sub_move() @ 0x001DBCD8
        // Blocks Triangle buffering during active Boss Charge-Up, and in Extreme blocks Circle (Basara Art)
        // while routing Circle presses to the taunt animation (r1_Provoke).
        void hook_sub_move_0x1dbcd8(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (!g_orig_sub_move)
            {
                ctx->pc = GPR_U32(ctx, 31);
                return;
            }

            const uint32_t orig_ra = GPR_U32(ctx, 31);
            const uint32_t pl_addr = GPR_U32(ctx, 4);

            g_orig_sub_move(rdram, ctx, runtime);

            if (ctx->pc != orig_ra || !is_human_player(rdram, pl_addr))
                return;

            const bool extreme_active = is_boss_mod_active() && (active_difficulty() == DIFF_EXTREME);
            const bool circle_pressed = extreme_active &&
                                        !is_player_dead(rdram, pl_addr) &&
                                        ((read_u32(rdram, pl_addr + OFF_PAD_TRIG) & PAD_MASK_BASARA) != 0u);

            bool is_charging = false;
            {
                std::lock_guard<std::mutex> lock(g_state_mutex);
                Player_Mod_State &st = get_player_state_locked(pl_addr);
                is_charging = st.is_custom_charging;
                if (circle_pressed)
                    st.extreme_circle_taunt_req = true;
            }

            if (is_charging)
                suppress_skill_input_during_charge(rdram, pl_addr);

            if (extreme_active)
                suppress_basara_art_inputs(rdram, pl_addr);
        }

        // Hook 11: cPl::r0_move() @ 0x001DB760
        // Drives Boss Charge-Up interception, active-charge Triangle lock, Drive cap enforcement,
        // and Extreme's strict Basara Art lockout + Circle taunt animation.
        void hook_r0_move_0x1db760(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (!g_orig_r0_move)
            {
                ctx->pc = GPR_U32(ctx, 31);
                return;
            }

            const uint32_t pl_addr = GPR_U32(ctx, 4);
            if (!is_human_player(rdram, pl_addr))
            {
                g_orig_r0_move(rdram, ctx, runtime);
                return;
            }

            enforce_drive_stock_cap(rdram, pl_addr);

            uint8_t cur_rno1 = read_u8(rdram, pl_addr + OFF_RNO1);
            uint8_t cur_rno2 = read_u8(rdram, pl_addr + OFF_RNO2);
            const int diff = active_difficulty();
            const bool boss_active = is_boss_mod_active();
            const bool extreme_active = boss_active && (diff == DIFF_EXTREME);
            const bool drive_active = (read_u32(rdram, pl_addr + OFF_STATUS_7A8) & FLAG_DRIVE_ACTIVE_7A8) != 0u;
            const bool is_dead_state = is_player_dead(rdram, pl_addr) ||
                                       cur_rno1 == ACTION_DIE_PROC ||
                                       cur_rno1 == ACTION_FLY_DIE_PROC;

            // Unwind-safe per-frame gauge reconciliation:
            // Catches Basara-to-Drive grants even if cPl::spAdd unwound to the EE scheduler (e.g. during
            // skills/SFX) or if an item/revive wrote 0x9B4 directly, and guarantees Hard/Extreme never
            // miss Drive->Basara drain or softlock at 100% Basara with 0 Drive stocks.
            bool need_drive_grant = false;
            bool mark_full_bar_granted = false;
            {
                std::lock_guard<std::mutex> lock(g_state_mutex);
                Player_Mod_State &st = get_player_state_locked(pl_addr);

                if (is_dead_state)
                {
                    st.drive_granted_for_full_bar = false;
                    st.drive_basara_drained_this_activation = false;
                    st.prev_drive_active = false;
                    st.prev_basara_ext_cur = 0;
                }
                else if (cur_rno1 != ACTION_EVENT)
                {
                    if (boss_active && (diff == DIFF_HARD || diff == DIFF_EXTREME))
                    {
                        const bool entered_drive_state = (cur_rno1 == ACTION_BASARA_DAMA && st.prev_rno1 != ACTION_BASARA_DAMA);
                        const bool entered_drive_flag = (drive_active && !st.prev_drive_active);
                        if ((entered_drive_state || entered_drive_flag) && !st.drive_basara_drained_this_activation)
                        {
                            write_u32(rdram, pl_addr + OFF_BASARA_CUR, 0u);
                            write_u32(rdram, pl_addr + OFF_BASARA_EXT_CUR, 0u);
                            st.drive_basara_drained_this_activation = true;
                            st.drive_granted_for_full_bar = false;
                            st.prev_basara_ext_cur = 0;
                        }
                    }

                    if (!drive_active && cur_rno1 != ACTION_BASARA_DAMA)
                        st.drive_basara_drained_this_activation = false;

                    if (g_basara_full_grants_drive.load(std::memory_order_relaxed) &&
                        cur_rno1 != ACTION_SP_COMBO &&
                        cur_rno1 != ACTION_BASARA_DAMA)
                    {
                        const int32_t cur_basara = read_s32(rdram, pl_addr + OFF_BASARA_CUR);
                        const int32_t max_basara = read_s32(rdram, pl_addr + OFF_BASARA_MAX);
                        const int32_t cur_ext = read_s32(rdram, pl_addr + OFF_BASARA_EXT_CUR);
                        const uint8_t cur_drive = read_u8(rdram, pl_addr + OFF_DRIVE_CUR);

                        if (max_basara > 0)
                        {
                            if (cur_basara < max_basara)
                            {
                                if (cur_ext > st.prev_basara_ext_cur)
                                    need_drive_grant = true;
                                st.drive_granted_for_full_bar = false;
                            }
                            else
                            {
                                if (!st.drive_granted_for_full_bar)
                                {
                                    need_drive_grant = true;
                                    mark_full_bar_granted = true;
                                }
                                else if (boss_active && (diff == DIFF_HARD || diff == DIFF_EXTREME) &&
                                         !drive_active && cur_drive == 0u)
                                {
                                    need_drive_grant = true;
                                    mark_full_bar_granted = true;
                                }
                            }
                        }
                        st.prev_basara_ext_cur = cur_ext;
                    }

                    st.prev_drive_active = drive_active;
                }
            }

            if (need_drive_grant)
            {
                const bool granted = grant_drive_from_full_basara(rdram, ctx, runtime, pl_addr);
                if (granted && mark_full_bar_granted)
                {
                    std::lock_guard<std::mutex> lock(g_state_mutex);
                    get_player_state_locked(pl_addr).drive_granted_for_full_bar = true;
                }
            }

            {
                std::lock_guard<std::mutex> lock(g_state_mutex);
                Player_Mod_State &st = get_player_state_locked(pl_addr);

                // Reset transient state on death or cutscene.
                if (is_player_dead(rdram, pl_addr) ||
                    cur_rno1 == ACTION_DIE_PROC ||
                    cur_rno1 == ACTION_FLY_DIE_PROC ||
                    cur_rno1 == ACTION_EVENT)
                {
                    clear_custom_charge_locked(st);
                    st.bypass_charge_once = false;
                    st.extreme_circle_taunt_req = false;
                    st.prev_rno1 = cur_rno1;
                }
                else
                {
                    // Extreme (True Boss NPC): strictly prohibit Basara Art and route Circle presses into taunt animation.
                    if (extreme_active)
                    {
                        suppress_basara_art_inputs(rdram, pl_addr);

                        if (cur_rno1 == ACTION_SP_COMBO)
                        {
                            clear_custom_charge_locked(st);
                            write_u8(rdram, pl_addr + OFF_RNO1, ACTION_WAIT);
                            write_u8(rdram, pl_addr + OFF_RNO2, 0u);
                            cur_rno1 = ACTION_WAIT;
                            cur_rno2 = 0u;
                        }

                        if (st.extreme_circle_taunt_req)
                        {
                            st.extreme_circle_taunt_req = false;
                            if (!st.is_custom_charging &&
                                !is_airborne(rdram, pl_addr) &&
                                cur_rno1 != ACTION_PROVOKE &&
                                cur_rno1 != ACTION_BASARA_DAMA)
                            {
                                call_guest_helper_ret(rdram, ctx, runtime, g_fn_del_atk_effect, ADDR_DEL_ATK_EFFECT, pl_addr);
                                write_u32(rdram, pl_addr + OFF_PAD_BUF_8A4, 0u);
                                write_u32(rdram, pl_addr + OFF_PAD_BUF_8A8, 0u);
                                write_u32(rdram, pl_addr + OFF_PAD_BUF_8AC, 0u);
                                write_u8(rdram, pl_addr + OFF_RNO1, ACTION_PROVOKE);
                                write_u8(rdram, pl_addr + OFF_RNO2, 0u);
                                cur_rno1 = ACTION_PROVOKE;
                                cur_rno2 = 0u;
                            }
                        }
                    }
                    else
                    {
                        st.extreme_circle_taunt_req = false;
                    }

                    // Protect active Boss Charge-Up from Triangle re-triggering or timer reset.
                    if (st.is_custom_charging)
                    {
                        suppress_skill_input_during_charge(rdram, pl_addr);
                        const uint16_t tame_timer = read_u16(rdram, pl_addr + OFF_TAME_TIMER);

                        if (st.charge_initialized && tame_timer > 0u)
                        {
                            if (is_unique_skill_rno(cur_rno1) || (cur_rno1 == ACTION_TAME && cur_rno2 == 0u))
                            {
                                write_u8(rdram, pl_addr + OFF_RNO1, ACTION_TAME);
                                write_u8(rdram, pl_addr + OFF_RNO2, 1u);
                                cur_rno1 = ACTION_TAME;
                                cur_rno2 = 1u;
                            }
                        }
                    }

                    // If a custom charge completed or got interrupted externally, handle handoff cleanly.
                    if (st.is_custom_charging && cur_rno1 != ACTION_TAME)
                    {
                        if (cur_rno1 == ACTION_WAIT && st.pending_action_rno1 != 0u)
                        {
                            const uint8_t queued = st.pending_action_rno1;
                            const uint8_t queued_slot = st.pending_ryuha_slot;
                            clear_custom_charge_locked(st);

                            if (!(extreme_active && queued == ACTION_SP_COMBO))
                            {
                                st.bypass_charge_once = true;
                                st.bypass_action_rno1 = queued;

                                write_u32(rdram, pl_addr + OFF_PAD_BUF_8A4, 0u);
                                write_u32(rdram, pl_addr + OFF_PAD_BUF_8A8, 0u);
                                write_u32(rdram, pl_addr + OFF_PAD_BUF_8AC, 0u);
                                suppress_skill_input_during_charge(rdram, pl_addr);

                                if (is_unique_skill_rno(queued))
                                {
                                    write_u8(rdram, pl_addr + OFF_RYUHA_SLOT, queued_slot);
                                    write_u8(rdram, pl_addr + OFF_RYUHA_LAST_SLOT, queued_slot);
                                }
                                write_u8(rdram, pl_addr + OFF_RNO1, queued);
                                write_u8(rdram, pl_addr + OFF_RNO2, 0u);
                                cur_rno1 = queued;
                                cur_rno2 = 0u;
                            }
                        }
                        else
                        {
                            clear_custom_charge_locked(st);
                        }
                    }

                    // Boss Charge-Up interception for Unique Skills (21..30) and Basara Art (31, except Extreme).
                    // Never triggers while already charging, never triggers for Guard (rno1 == 2).
                    if (!st.is_custom_charging &&
                        g_boss_charge_enabled.load(std::memory_order_relaxed) &&
                        is_boss_charge_target_rno(cur_rno1) &&
                        !(extreme_active && cur_rno1 == ACTION_SP_COMBO) &&
                        cur_rno2 == 0u &&
                        cur_rno1 != st.prev_rno1)
                    {
                        if (st.bypass_charge_once && st.bypass_action_rno1 == cur_rno1)
                        {
                            st.bypass_charge_once = false;
                            st.bypass_action_rno1 = 0u;
                        }
                        else if (!is_airborne(rdram, pl_addr))
                        {
                            st.is_custom_charging = true;
                            st.charge_initialized = false;
                            st.pending_action_rno1 = cur_rno1;
                            st.pending_ryuha_slot = read_u8(rdram, pl_addr + OFF_RYUHA_SLOT) & 1u;

                            call_guest_helper_ret(rdram, ctx, runtime, g_fn_del_atk_effect, ADDR_DEL_ATK_EFFECT, pl_addr);
                            suppress_skill_input_during_charge(rdram, pl_addr);
                            write_u8(rdram, pl_addr + OFF_RNO1, ACTION_TAME);
                            write_u8(rdram, pl_addr + OFF_RNO2, 0u);
                            cur_rno1 = ACTION_TAME;
                            cur_rno2 = 0u;
                            g_boss_charges_count.fetch_add(1u, std::memory_order_relaxed);
                        }
                    }

                    // Hard difficulty fallback: entering Basara Art directly also depletes Drive stock.
                    if (is_boss_mod_active() && diff == DIFF_HARD &&
                        cur_rno1 == ACTION_SP_COMBO && cur_rno2 == 0u && cur_rno1 != st.prev_rno1)
                    {
                        write_u8(rdram, pl_addr + OFF_DRIVE_CUR, 0u);
                        if ((read_u32(rdram, pl_addr + OFF_STATUS_7A8) & FLAG_DRIVE_ACTIVE_7A8) != 0u)
                            write_u16(rdram, pl_addr + OFF_DRIVE_TIMER, 0u);
                    }

                    st.prev_rno1 = cur_rno1;
                }
            }

            // Tail-call original r0_move so SN-REL overlay unwinding remains 100% intact.
            g_orig_r0_move(rdram, ctx, runtime);
        }

        // Hook 12: cPl::r1_Tame() @ 0x001E3048
        // Force-loads NPC boss charge animation (motNo=97), plays native stage boss SE + voice/shout,
        // maintains hyper-armor, prevents timer extension, and transitions smoothly to the queued skill/Basara Art.
        void hook_r1_tame_0x1e3048(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (!g_orig_r1_tame)
            {
                ctx->pc = GPR_U32(ctx, 31);
                return;
            }

            const uint32_t orig_ra = GPR_U32(ctx, 31);
            const uint32_t pl_addr = GPR_U32(ctx, 4);

            bool custom_charging = false;
            bool already_initialized = false;
            uint8_t pending_rno1 = 0u;
            uint8_t pending_slot = 0u;
            uint32_t shout_idx = 0u;

            if (is_human_player(rdram, pl_addr))
            {
                std::lock_guard<std::mutex> lock(g_state_mutex);
                auto it = g_player_states.find(pl_addr & PS2_RAM_MASK);
                if (it != g_player_states.end() && it->second.is_custom_charging)
                {
                    custom_charging = true;
                    already_initialized = it->second.charge_initialized;
                    pending_rno1 = it->second.pending_action_rno1;
                    pending_slot = it->second.pending_ryuha_slot;
                    shout_idx = it->second.shout_toggle;
                }
            }

            if (!custom_charging)
            {
                g_orig_r1_tame(rdram, ctx, runtime);
                return;
            }

            suppress_skill_input_during_charge(rdram, pl_addr);

            // Prevent re-initializing an already-running charge if anything reset rno2 to 0.
            if (already_initialized && read_u8(rdram, pl_addr + OFF_RNO2) == 0u)
                write_u8(rdram, pl_addr + OFF_RNO2, 1u);

            const bool is_init_frame = (!already_initialized && read_u8(rdram, pl_addr + OFF_RNO2) == 0u);
            uint32_t orig_mot_pack = 0u;
            uint32_t orig_seq_pack = 0u;
            bool swapped_packs = false;

            if (is_init_frame)
            {
                orig_mot_pack = read_u32(rdram, pl_addr + OFF_MOT_PACK);
                orig_seq_pack = read_u32(rdram, pl_addr + OFF_SEQ_PACK);

                uint32_t syn_mot_pack = 0u;
                uint32_t syn_seq_pack = 0u;
                if (ensure_boss_charge_motion_loaded(rdram, ctx, runtime, pl_addr,
                                                     orig_mot_pack, syn_mot_pack, syn_seq_pack))
                {
                    write_u32(rdram, pl_addr + OFF_MOT_PACK, syn_mot_pack);
                    if (syn_seq_pack != 0u)
                        write_u32(rdram, pl_addr + OFF_SEQ_PACK, syn_seq_pack);
                    swapped_packs = true;
                }
            }

            g_orig_r1_tame(rdram, ctx, runtime);

            if (swapped_packs)
            {
                write_u32(rdram, pl_addr + OFF_MOT_PACK, orig_mot_pack);
                write_u32(rdram, pl_addr + OFF_SEQ_PACK, orig_seq_pack);
            }

            if (ctx->pc != orig_ra)
                return;

            if (is_init_frame)
            {
                const int dur = std::clamp(g_charge_duration_frames.load(std::memory_order_relaxed), 6, 120);
                write_u16(rdram, pl_addr + OFF_TAME_TIMER, static_cast<uint16_t>(dur));

                trigger_boss_charge_audio(rdram, ctx, runtime, pl_addr, pending_rno1, shout_idx);

                std::lock_guard<std::mutex> lock(g_state_mutex);
                auto it = g_player_states.find(pl_addr & PS2_RAM_MASK);
                if (it != g_player_states.end())
                {
                    it->second.charge_initialized = true;
                    ++it->second.shout_toggle;
                }
            }

            if (g_hyper_armor_enabled.load(std::memory_order_relaxed))
                write_u16(rdram, pl_addr + OFF_POISE_TIMER, 20u);

            // When r1_Tame finishes its countdown it writes rno1 = 0; immediately hand off to queued skill/Basara.
            const uint8_t after_rno1 = read_u8(rdram, pl_addr + OFF_RNO1);
            if (after_rno1 == ACTION_WAIT && pending_rno1 != 0u)
            {
                const bool extreme_block = is_boss_mod_active() &&
                                           (active_difficulty() == DIFF_EXTREME) &&
                                           (pending_rno1 == ACTION_SP_COMBO);

                std::lock_guard<std::mutex> lock(g_state_mutex);
                Player_Mod_State &st = get_player_state_locked(pl_addr);
                clear_custom_charge_locked(st);

                if (!extreme_block)
                {
                    st.bypass_charge_once = true;
                    st.bypass_action_rno1 = pending_rno1;
                    st.prev_rno1 = ACTION_TAME;

                    write_u32(rdram, pl_addr + OFF_PAD_BUF_8A4, 0u);
                    write_u32(rdram, pl_addr + OFF_PAD_BUF_8A8, 0u);
                    write_u32(rdram, pl_addr + OFF_PAD_BUF_8AC, 0u);
                    suppress_skill_input_during_charge(rdram, pl_addr);

                    if (is_unique_skill_rno(pending_rno1))
                    {
                        write_u8(rdram, pl_addr + OFF_RYUHA_SLOT, pending_slot);
                        write_u8(rdram, pl_addr + OFF_RYUHA_LAST_SLOT, pending_slot);
                    }
                    write_u8(rdram, pl_addr + OFF_RNO1, pending_rno1);
                    write_u8(rdram, pl_addr + OFF_RNO2, 0u);
                }
            }
        }

        // Hook 13: cPl::ckSuperArmor() @ 0x001F7FF8
        // Uses Capcom's native super-armor bit (cPl + 0x7A0 bit 0x40000) during custom Boss Charge-Up.
        void hook_ck_super_armor_0x1f7ff8(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (!g_orig_ck_super_armor)
            {
                ctx->pc = GPR_U32(ctx, 31);
                return;
            }

            const uint32_t orig_ra = GPR_U32(ctx, 31);
            const uint32_t pl_addr = GPR_U32(ctx, 4);

            bool force_armor = false;
            if (g_hyper_armor_enabled.load(std::memory_order_relaxed) && is_human_player(rdram, pl_addr))
            {
                std::lock_guard<std::mutex> lock(g_state_mutex);
                auto it = g_player_states.find(pl_addr & PS2_RAM_MASK);
                if (it != g_player_states.end() &&
                    it->second.is_custom_charging &&
                    read_u8(rdram, pl_addr + OFF_RNO1) == ACTION_TAME)
                {
                    force_armor = true;
                }
            }

            uint32_t saved_7a0 = 0u;
            if (force_armor)
            {
                saved_7a0 = read_u32(rdram, pl_addr + OFF_STATUS_7A0);
                write_u32(rdram, pl_addr + OFF_STATUS_7A0, saved_7a0 | FLAG_SUPER_ARMOR_7A0);
            }

            g_orig_ck_super_armor(rdram, ctx, runtime);

            if (force_armor && ctx->pc == orig_ra)
            {
                const uint32_t now_7a0 = read_u32(rdram, pl_addr + OFF_STATUS_7A0);
                const uint32_t restored = (now_7a0 & ~FLAG_SUPER_ARMOR_7A0) | (saved_7a0 & FLAG_SUPER_ARMOR_7A0);
                write_u32(rdram, pl_addr + OFF_STATUS_7A0, restored);
            }
        }

        std::string trim_ascii(std::string s)
        {
            auto is_ws = [](unsigned char c) { return std::isspace(c) != 0; };
            while (!s.empty() && is_ws(static_cast<unsigned char>(s.front())))
                s.erase(s.begin());
            while (!s.empty() && is_ws(static_cast<unsigned char>(s.back())))
                s.pop_back();
            return s;
        }
    } // namespace

    void load_config()
    {
        std::ifstream in(CONFIG_FILENAME);
        if (!in.is_open())
            return;

        Boss_Mod_Config cfg = get_config();
        std::string line;
        while (std::getline(in, line))
        {
            const size_t eq = line.find('=');
            if (eq == std::string::npos)
                continue;

            const std::string key = trim_ascii(line.substr(0, eq));
            const std::string val = trim_ascii(line.substr(eq + 1));
            if (key.empty() || key[0] == '#' || key[0] == ';')
                continue;

            try
            {
                const int iv = std::stoi(val);
                if (key == "basara_full_grants_drive")
                    cfg.basara_full_grants_drive = (iv != 0);
                else if (key == "boss_charge_enabled")
                    cfg.boss_charge_enabled = (iv != 0);
                else if (key == "hyper_armor_enabled")
                    cfg.hyper_armor_enabled = (iv != 0);
                else if (key == "unlock_all_enabled")
                    cfg.unlock_all_enabled = (iv != 0);
                else if (key == "boss_difficulty")
                    cfg.boss_difficulty = std::clamp(iv, static_cast<int>(DIFF_EASY), static_cast<int>(DIFF_EXTREME));
                else if (key == "charge_duration_frames")
                    cfg.charge_duration_frames = std::clamp(iv, 6, 120);
                else if (key == "voice_mode")
                    cfg.voice_mode = std::clamp(iv, 0, 2);
            }
            catch (...)
            {
            }
        }
        set_config(cfg);
    }

    void save_config()
    {
        const Boss_Mod_Config cfg = get_config();
        std::ofstream out(CONFIG_FILENAME, std::ios::trunc);
        if (!out.is_open())
            return;

        out << "# Sengoku Basara 2: Heroes - Boss Mode Mod (by Schryzon)\n";
        out << "# boss_difficulty: 0=Easy, 1=Normal, 2=Hard, 3=Extreme (True Boss NPC)\n";
        out << "basara_full_grants_drive=" << (cfg.basara_full_grants_drive ? 1 : 0) << "\n";
        out << "boss_charge_enabled=" << (cfg.boss_charge_enabled ? 1 : 0) << "\n";
        out << "hyper_armor_enabled=" << (cfg.hyper_armor_enabled ? 1 : 0) << "\n";
        out << "unlock_all_enabled=" << (cfg.unlock_all_enabled ? 1 : 0) << "\n";
        out << "boss_difficulty=" << cfg.boss_difficulty << "\n";
        out << "charge_duration_frames=" << cfg.charge_duration_frames << "\n";
        out << "voice_mode=" << cfg.voice_mode << "\n";
    }

    void reset_defaults()
    {
        set_config(Boss_Mod_Config{});
        save_config();
    }

    Boss_Mod_Config get_config()
    {
        Boss_Mod_Config cfg{};
        cfg.basara_full_grants_drive = g_basara_full_grants_drive.load(std::memory_order_relaxed);
        cfg.boss_charge_enabled = g_boss_charge_enabled.load(std::memory_order_relaxed);
        cfg.hyper_armor_enabled = g_hyper_armor_enabled.load(std::memory_order_relaxed);
        cfg.unlock_all_enabled = g_unlock_all_enabled.load(std::memory_order_relaxed);
        cfg.boss_difficulty = g_boss_difficulty.load(std::memory_order_relaxed);
        cfg.charge_duration_frames = g_charge_duration_frames.load(std::memory_order_relaxed);
        cfg.voice_mode = g_voice_mode.load(std::memory_order_relaxed);
        return cfg;
    }

    void set_config(const Boss_Mod_Config &cfg)
    {
        const bool was_active = is_boss_mod_active();
        const int old_diff = g_boss_difficulty.load(std::memory_order_relaxed);
        const int clamped_diff = std::clamp(cfg.boss_difficulty,
                                            static_cast<int>(DIFF_EASY),
                                            static_cast<int>(DIFF_EXTREME));

        g_basara_full_grants_drive.store(cfg.basara_full_grants_drive, std::memory_order_relaxed);
        g_boss_charge_enabled.store(cfg.boss_charge_enabled, std::memory_order_relaxed);
        g_hyper_armor_enabled.store(cfg.hyper_armor_enabled, std::memory_order_relaxed);
        g_unlock_all_enabled.store(cfg.unlock_all_enabled, std::memory_order_relaxed);
        g_boss_difficulty.store(clamped_diff, std::memory_order_relaxed);
        g_charge_duration_frames.store(std::clamp(cfg.charge_duration_frames, 6, 120), std::memory_order_relaxed);
        g_voice_mode.store(std::clamp(cfg.voice_mode, 0, 2), std::memory_order_relaxed);

        const bool now_active = is_boss_mod_active();
        if (now_active && (!was_active || clamped_diff != old_diff))
            g_activation_seq.fetch_add(1u, std::memory_order_relaxed);
    }

    bool is_boss_mod_active()
    {
        return g_boss_charge_enabled.load(std::memory_order_relaxed) ||
               g_basara_full_grants_drive.load(std::memory_order_relaxed);
    }

    const char *get_difficulty_name(int diff)
    {
        switch (diff)
        {
        case DIFF_EASY:
            return "Easy";
        case DIFF_NORMAL:
            return "Normal";
        case DIFF_HARD:
            return "Hard";
        case DIFF_EXTREME:
            return "Extreme";
        default:
            return "Normal";
        }
    }

    uint32_t get_activation_seq()
    {
        return g_activation_seq.load(std::memory_order_relaxed);
    }

    Boss_Mod_Telemetry get_telemetry()
    {
        Boss_Mod_Telemetry t{};
        t.drive_grants_count = g_drive_grants_count.load(std::memory_order_relaxed);
        t.boss_charges_count = g_boss_charges_count.load(std::memory_order_relaxed);
        t.boss_mot_loaded_count = g_boss_mot_loaded_count.load(std::memory_order_relaxed);
        t.native_boss_se_count = g_native_boss_se_count.load(std::memory_order_relaxed);
        t.unlock_all_applied_count = g_unlock_all_applied_count.load(std::memory_order_relaxed);
        t.hooked_count = g_hooked_count.load(std::memory_order_relaxed);
        return t;
    }

    bool apply_unlock_all_now(uint8_t *rdram)
    {
        return apply_unlock_all_internal(rdram);
    }

    int apply_overrides(PS2Runtime &runtime)
    {
        load_config();

        {
            std::lock_guard<std::mutex> lock(g_state_mutex);
            g_player_states.clear();
            g_boss_motion_cache.clear();
            g_linkdata_afs_path.clear();
        }

        // Resolve pure static helper targets.
        g_fn_get_p_room = lookup_orig_fn(ADDR_GET_P_ROOM);
        g_fn_mem_alloc = lookup_orig_fn(ADDR_MEM_ALLOC);
        g_fn_mtn_offset_to_phys = lookup_orig_fn(ADDR_MTN_OFFSET_TO_PHYS);
        g_fn_get_pl_id = lookup_orig_fn(ADDR_GET_PL_ID);
        g_fn_del_atk_effect = lookup_orig_fn(ADDR_DEL_ATK_EFFECT);
        g_fn_pl_se_req_3d = lookup_orig_fn(ADDR_PL_SE_REQ_3D);
        g_fn_snd_se_req_3d = lookup_orig_fn(ADDR_SND_SE_REQ_3D);
        g_fn_play_voice = lookup_orig_fn(ADDR_PLAY_VOICE);

        int hooked = 0;
        auto bind_hook = [&](uint32_t pc,
                             PS2Runtime::RecompiledFunction &orig_out,
                             PS2Runtime::RecompiledFunction replacement)
        {
            orig_out = lookup_orig_fn(pc);
            if (orig_out && runtime.replaceFunction(pc, replacement))
                ++hooked;
        };

        bind_hook(ADDR_GAME_R1_TITLE, g_orig_game_r1_title, &hook_game_r1_title_0x1ae290);
        bind_hook(ADDR_GAME_R1_PLAYER_SELECT, g_orig_game_r1_player_select, &hook_game_r1_player_select_0x1ae398);
        bind_hook(ADDR_SET_SAVE_FROM_CARD, g_orig_set_save_from_card, &hook_set_save_from_card_0x1b2138);
        bind_hook(ADDR_BASARA_DAMA_LV_UP, g_orig_basara_dama_lv_up, &hook_basara_dama_lv_up_0x1eb3a0);
        bind_hook(ADDR_BASARA_DAMA_LV_UP_SUB, g_orig_basara_dama_lv_up_sub, &hook_basara_dama_lv_up_sub_0x1eb3f8);
        bind_hook(ADDR_BASARA_DAMA_START_CHECK, g_orig_basara_dama_start_check, &hook_basara_dama_start_check_0x1f8d48);
        bind_hook(ADDR_PL_SP_COMBO_START, g_orig_pl_sp_combo_start, &hook_pl_sp_combo_start_0x1fc408);
        bind_hook(ADDR_PL_GAUGE_CALC, g_orig_pl_gauge_calc, &hook_pl_gauge_calc_0x1e8ce0);
        bind_hook(ADDR_SP_ADD, g_orig_sp_add, &hook_sp_add_0x1f9848);
        bind_hook(ADDR_SUB_MOVE, g_orig_sub_move, &hook_sub_move_0x1dbcd8);
        bind_hook(ADDR_R0_MOVE, g_orig_r0_move, &hook_r0_move_0x1db760);
        bind_hook(ADDR_R1_TAME, g_orig_r1_tame, &hook_r1_tame_0x1e3048);
        bind_hook(ADDR_CK_SUPER_ARMOR, g_orig_ck_super_armor, &hook_ck_super_armor_0x1f7ff8);

        g_hooked_count.store(static_cast<uint32_t>(hooked), std::memory_order_relaxed);
        std::cerr << "[basara_boss_mod] SLPM_668.48: bound " << hooked << "/13 hooks"
                  << " (diff=" << get_difficulty_name(active_difficulty())
                  << ", helpers: alloc=" << (g_fn_mem_alloc ? "ok" : "miss")
                  << ", mtnReloc=" << (g_fn_mtn_offset_to_phys ? "ok" : "miss")
                  << ", plId=" << (g_fn_get_pl_id ? "ok" : "miss")
                  << ", room=" << (g_fn_get_p_room ? "ok" : "miss")
                  << ", delEff=" << (g_fn_del_atk_effect ? "ok" : "miss")
                  << ", plSe=" << (g_fn_pl_se_req_3d ? "ok" : "miss")
                  << ", sndSe=" << (g_fn_snd_se_req_3d ? "ok" : "miss")
                  << ", voice=" << (g_fn_play_voice ? "ok" : "miss") << ")"
                  << std::endl;
        return hooked;
    }
} // namespace basara::boss_mod
