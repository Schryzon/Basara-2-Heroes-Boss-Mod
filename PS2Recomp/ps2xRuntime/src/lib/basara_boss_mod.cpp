#include "runtime/basara_boss_mod.h"

#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"

#include <algorithm>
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

namespace basara::boss_mod
{
    namespace
    {
        // Verified SLPM_668.48 (PCSX2 CRC CA857E71) function addresses from SNR2 table.
        enum Guest_Address : uint32_t
        {
            ADDR_R0_MOVE = 0x001DB760u,
            ADDR_R1_TAME = 0x001E3048u,
            ADDR_BASARA_DAMA_LV_UP = 0x001EB3A0u,
            ADDR_CK_SUPER_ARMOR = 0x001F7FF8u,
            ADDR_DEL_ATK_EFFECT = 0x001F87D8u,
            ADDR_RESET_WEP_MOVE = 0x001F89D0u,
            ADDR_SP_ADD = 0x001F9848u,
            ADDR_SEQ_CANCEL_BY_ATK = 0x001FD9F8u,
            ADDR_SEQ_CANCEL_BY_NORM = 0x001FDA08u,
            ADDR_SEQ_CANCEL_HIGH_RANK = 0x001FDA18u,
            ADDR_PLAY_VOICE = 0x00237608u,
            ADDR_GLOBAL_C_VOICE = 0x0052FDA8u
        };

        // Verified cPl action state IDs (cPl + 0x4E5, r0_move jump table @ 0x003D1540).
        enum Action_Id : uint8_t
        {
            ACTION_WAIT = 0u,
            ACTION_RUN = 1u,
            ACTION_GUARD_LOOP = 2u,
            ACTION_JUMP_READY = 6u,
            ACTION_JUMP_UP = 7u,
            ACTION_JUMP_DOWN = 8u,
            ACTION_KAIHI = 10u,
            ACTION_TAME = 14u,
            ACTION_PROVOKE = 15u,
            ACTION_L_ATTACK = 17u,
            ACTION_L_ATTACK_JUMP = 19u,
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
            OFF_RNO1 = 0x4E5u,
            OFF_RNO2 = 0x4E6u,
            OFF_FLAGS_4F0 = 0x4F0u,
            OFF_HP = 0x4F8u,
            OFF_POISE_TIMER = 0x670u,
            OFF_STATUS_7A0 = 0x7A0u,
            OFF_STATUS_7A8 = 0x7A8u,
            OFF_TAME_TIMER = 0x7FCu,
            OFF_RYUHA_EQUIP = 0x884u,
            OFF_RYUHA_SLOT = 0x88Au,
            OFF_RYUHA_LAST_SLOT = 0x88Cu,
            OFF_ACT_STATE_894 = 0x894u,
            OFF_PAD_HELD = 0x8B0u,
            OFF_PAD_TRIG = 0x8B8u,
            OFF_BASARA_CUR = 0x9B4u,
            OFF_BASARA_MAX = 0x9BCu,
            OFF_PL_ID = 0xA36u,
            OFF_DRIVE_CUR = 0xA3Du,
            OFF_DRIVE_MAX = 0xA3Eu
        };

        // Verified raw pad masks in cPl + 0x8B0 / 0x8B8 (from setPlPadData @ 0x001EA9A0).
        enum Pad_Mask : uint32_t
        {
            PAD_MASK_DRIVE = 0x0001u,
            PAD_MASK_SKILL_SWAP = 0x0004u,
            PAD_MASK_GUARD = 0x0008u,
            PAD_MASK_SKILL = 0x0010u,
            PAD_MASK_BASARA = 0x0020u,
            PAD_MASK_JUMP = 0x0040u,
            PAD_MASK_ATTACK = 0x0080u,
            PAD_MASK_DIR = 0xF000u
        };

        constexpr uint32_t FLAG_PLAYER_MASK = 0x00000003u;
        constexpr uint32_t FLAG_DEAD_4F0 = 0x00000100u;
        constexpr uint32_t FLAG_DEAD_7A8 = 0x20000000u;
        constexpr uint32_t FLAG_AIRBORNE_7A8 = 0x00000200u;
        constexpr uint32_t FLAG_SUPER_ARMOR_7A0 = 0x00040000u;
        constexpr uint32_t VOICE_CATEGORY_DRIVE = 7u;
        constexpr uint32_t VOICE_CATEGORY_PROVOKE = 8u;
        constexpr uint32_t GUEST_RAM_LIMIT = 0x02000000u;
        constexpr uint32_t GUEST_SENTINEL_RA = 0x00000004u;
        constexpr const char *CONFIG_FILENAME = "boss_mod.ini";

        struct Player_Mod_State
        {
            bool is_custom_charging = false;
            bool bypass_charge_once = false;
            uint8_t pending_action_rno1 = 0u;
            uint8_t pending_ryuha_slot = 0u;
            uint8_t bypass_action_rno1 = 0u;
            uint8_t prev_rno1 = 0u;
            uint32_t action_elapsed_frames = 0u;
            uint32_t charge_elapsed_frames = 0u;
            uint32_t shout_toggle = 0u;
        };

        std::atomic<bool> g_basara_full_grants_drive{true};
        std::atomic<bool> g_boss_charge_enabled{true};
        std::atomic<bool> g_hyper_armor_enabled{true};
        std::atomic<bool> g_action_cancel_enabled{true};
        std::atomic<int> g_charge_duration_frames{30};
        std::atomic<int> g_cancel_grace_frames{6};
        std::atomic<int> g_voice_mode{VOICE_MODE_BOSS_SE_AND_SHOUT};

        std::atomic<uint32_t> g_drive_grants_count{0u};
        std::atomic<uint32_t> g_boss_charges_count{0u};
        std::atomic<uint32_t> g_action_cancels_count{0u};
        std::atomic<uint32_t> g_hooked_count{0u};

        std::mutex g_state_mutex;
        std::unordered_map<uint32_t, Player_Mod_State> g_player_states;

        PS2Runtime::RecompiledFunction g_orig_r0_move = nullptr;
        PS2Runtime::RecompiledFunction g_orig_r1_tame = nullptr;
        PS2Runtime::RecompiledFunction g_orig_basara_dama_lv_up = nullptr;
        PS2Runtime::RecompiledFunction g_orig_ck_super_armor = nullptr;
        PS2Runtime::RecompiledFunction g_orig_del_atk_effect = nullptr;
        PS2Runtime::RecompiledFunction g_orig_reset_wep_move = nullptr;
        PS2Runtime::RecompiledFunction g_orig_sp_add = nullptr;
        PS2Runtime::RecompiledFunction g_orig_seq_cancel_atk = nullptr;
        PS2Runtime::RecompiledFunction g_orig_seq_cancel_norm = nullptr;
        PS2Runtime::RecompiledFunction g_orig_seq_cancel_high = nullptr;
        PS2Runtime::RecompiledFunction g_orig_play_voice = nullptr;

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

        // Safely invokes a pure static AOT helper in SLPM_668.48 without disturbing caller registers.
        void call_guest_helper(uint8_t *rdram,
                               R5900Context *ctx,
                               PS2Runtime *runtime,
                               PS2Runtime::RecompiledFunction fn,
                               uint32_t fn_pc,
                               uint32_t a0,
                               uint32_t a1 = 0u,
                               uint32_t a2 = 0u,
                               uint32_t a3 = 0u,
                               uint32_t t0 = 0u,
                               uint32_t t1 = 0u)
        {
            if (!fn || !rdram || !ctx || !runtime)
                return;

            const R5900Context saved_ctx = *ctx;
            set_reg_u32(ctx, 4, a0);
            set_reg_u32(ctx, 5, a1);
            set_reg_u32(ctx, 6, a2);
            set_reg_u32(ctx, 7, a3);
            set_reg_u32(ctx, 8, t0);
            set_reg_u32(ctx, 9, t1);
            set_reg_u32(ctx, 31, GUEST_SENTINEL_RA);
            ctx->pc = fn_pc;
            fn(rdram, ctx, runtime);
            *ctx = saved_ctx;
        }

        Player_Mod_State &get_player_state_locked(uint32_t pl_addr)
        {
            return g_player_states[pl_addr & PS2_RAM_MASK];
        }

        void clear_custom_charge_locked(Player_Mod_State &st)
        {
            st.is_custom_charging = false;
            st.pending_action_rno1 = 0u;
            st.charge_elapsed_frames = 0u;
        }

        void cleanup_before_action_cancel(uint8_t *rdram,
                                          R5900Context *ctx,
                                          PS2Runtime *runtime,
                                          uint32_t pl_addr)
        {
            call_guest_helper(rdram, ctx, runtime, g_orig_del_atk_effect, ADDR_DEL_ATK_EFFECT, pl_addr);
            call_guest_helper(rdram, ctx, runtime, g_orig_reset_wep_move, ADDR_RESET_WEP_MOVE, pl_addr);
            write_u32(rdram, pl_addr + OFF_ACT_STATE_894, 3u);
            write_u8(rdram, pl_addr + OFF_RNO2, 0u);
        }

        void trigger_character_charge_shout(uint8_t *rdram,
                                            R5900Context *ctx,
                                            PS2Runtime *runtime,
                                            uint32_t pl_addr,
                                            uint8_t pending_rno1,
                                            uint32_t shout_index)
        {
            if (!g_orig_play_voice)
                return;

            const uint32_t pl_id = read_u16(rdram, pl_addr + OFF_PL_ID);
            // Category 7 = Sengoku Drive / intense shout, Category 8 = Provoke / taunt battle cry.
            const uint32_t category = (pending_rno1 == ACTION_SP_COMBO || (shout_index & 1u) == 0u)
                                          ? VOICE_CATEGORY_DRIVE
                                          : VOICE_CATEGORY_PROVOKE;
            call_guest_helper(rdram, ctx, runtime,
                              g_orig_play_voice, ADDR_PLAY_VOICE,
                              ADDR_GLOBAL_C_VOICE, pl_id, category, 1u, 0u, 100u);
        }

        // Attempts fluid canceling out of normal attacks (17), unique skills (21..30),
        // or unique skill charge-ups (14) once past the configured startup grace window.
        bool try_fluid_action_cancel(uint8_t *rdram,
                                     R5900Context *ctx,
                                     PS2Runtime *runtime,
                                     uint32_t pl_addr,
                                     uint8_t cur_rno1,
                                     Player_Mod_State &st)
        {
            if (!g_action_cancel_enabled.load(std::memory_order_relaxed))
                return false;

            const int grace = std::clamp(g_cancel_grace_frames.load(std::memory_order_relaxed), 0, 30);
            if (static_cast<int>(st.action_elapsed_frames) < grace)
                return false;

            const bool in_normal = (cur_rno1 == ACTION_L_ATTACK);
            const bool in_skill = is_unique_skill_rno(cur_rno1);
            const bool in_skill_charge = (cur_rno1 == ACTION_TAME &&
                                          st.is_custom_charging &&
                                          is_unique_skill_rno(st.pending_action_rno1));
            if (!in_normal && !in_skill && !in_skill_charge)
                return false;

            const uint32_t pad_held = read_u32(rdram, pl_addr + OFF_PAD_HELD);
            const uint32_t pad_trig = read_u32(rdram, pl_addr + OFF_PAD_TRIG);
            if (pad_trig == 0u)
                return false;

            const bool airborne = is_airborne(rdram, pl_addr);
            uint8_t next_rno1 = 0xFFu;

            // 1. Guard + Direction -> Evade (grounded), or Guard alone -> Guard / Air-drop.
            const bool guard_evade = ((pad_held & PAD_MASK_GUARD) != 0u && (pad_trig & PAD_MASK_DIR) != 0u) ||
                                     ((pad_trig & PAD_MASK_GUARD) != 0u && (pad_held & PAD_MASK_DIR) != 0u);
            if (guard_evade && !airborne)
            {
                next_rno1 = ACTION_KAIHI;
            }
            else if ((pad_trig & PAD_MASK_JUMP) != 0u && !airborne)
            {
                next_rno1 = ACTION_JUMP_READY;
            }
            else if ((pad_trig & PAD_MASK_GUARD) != 0u)
            {
                next_rno1 = airborne ? ACTION_JUMP_DOWN : ACTION_GUARD_LOOP;
            }
            else if ((pad_trig & PAD_MASK_SKILL) != 0u && !in_skill_charge)
            {
                const uint8_t slot = read_u8(rdram, pl_addr + OFF_RYUHA_SLOT) & 1u;
                const uint8_t ryuha_id = read_u8(rdram, pl_addr + OFF_RYUHA_EQUIP + slot);
                if (ryuha_id <= 9u)
                {
                    write_u8(rdram, pl_addr + OFF_RYUHA_LAST_SLOT, slot);
                    next_rno1 = static_cast<uint8_t>(ACTION_RYUHA_MIN + ryuha_id);
                }
            }
            else if ((pad_trig & PAD_MASK_ATTACK) != 0u && in_skill)
            {
                // Allow canceling out of a Unique Skill back into a normal attack string (never self-cancel lAttack).
                next_rno1 = airborne ? ACTION_L_ATTACK_JUMP : ACTION_L_ATTACK;
            }

            if (next_rno1 == 0xFFu)
                return false;

            cleanup_before_action_cancel(rdram, ctx, runtime, pl_addr);
            clear_custom_charge_locked(st);
            st.bypass_charge_once = false;
            st.action_elapsed_frames = 0u;
            write_u8(rdram, pl_addr + OFF_RNO1, next_rno1);
            write_u8(rdram, pl_addr + OFF_RNO2, 0u);
            g_action_cancels_count.fetch_add(1u, std::memory_order_relaxed);
            return true;
        }

        // Hook 1: cPl::spAdd(int) @ 0x001F9848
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
            if (track_human)
            {
                before_basara = read_s32(rdram, pl_addr + OFF_BASARA_CUR);
                max_basara = read_s32(rdram, pl_addr + OFF_BASARA_MAX);
            }

            g_orig_sp_add(rdram, ctx, runtime);

            if (!track_human || ctx->pc != orig_ra || max_basara <= 0)
                return;

            const int32_t after_basara = read_s32(rdram, pl_addr + OFF_BASARA_CUR);
            if (before_basara < max_basara && after_basara >= max_basara)
            {
                const uint8_t cur_drive = read_u8(rdram, pl_addr + OFF_DRIVE_CUR);
                const uint8_t max_drive = read_u8(rdram, pl_addr + OFF_DRIVE_MAX);
                if (cur_drive < max_drive)
                {
                    if (g_orig_basara_dama_lv_up)
                    {
                        call_guest_helper(rdram, ctx, runtime,
                                          g_orig_basara_dama_lv_up, ADDR_BASARA_DAMA_LV_UP,
                                          pl_addr, 1u);
                    }
                    else
                    {
                        write_u8(rdram, pl_addr + OFF_DRIVE_CUR, static_cast<uint8_t>(cur_drive + 1u));
                    }
                    g_drive_grants_count.fetch_add(1u, std::memory_order_relaxed);
                }
            }
        }

        // Hook 2: cPl::r0_move() @ 0x001DB760
        // Drives Fluid Action Cancels and Boss Charge-Up interception before dispatching rno1.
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

            uint8_t cur_rno1 = read_u8(rdram, pl_addr + OFF_RNO1);
            uint8_t cur_rno2 = read_u8(rdram, pl_addr + OFF_RNO2);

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
                    st.prev_rno1 = cur_rno1;
                    st.action_elapsed_frames = 0u;
                }
                else
                {
                    // If a custom charge completed or got interrupted externally, handle handoff cleanly.
                    if (st.is_custom_charging && cur_rno1 != ACTION_TAME)
                    {
                        if (cur_rno1 == ACTION_WAIT && st.pending_action_rno1 != 0u)
                        {
                            const uint8_t queued = st.pending_action_rno1;
                            const uint8_t queued_slot = st.pending_ryuha_slot;
                            clear_custom_charge_locked(st);
                            st.bypass_charge_once = true;
                            st.bypass_action_rno1 = queued;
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
                        else
                        {
                            clear_custom_charge_locked(st);
                        }
                    }

                    // Track elapsed frames in the current action state.
                    if (cur_rno1 != st.prev_rno1)
                    {
                        st.action_elapsed_frames = 0u;
                    }
                    else
                    {
                        ++st.action_elapsed_frames;
                    }

                    // Step A: Fluid Action Canceling (may change cur_rno1 to a new action or skill).
                    if (try_fluid_action_cancel(rdram, ctx, runtime, pl_addr, cur_rno1, st))
                    {
                        cur_rno1 = read_u8(rdram, pl_addr + OFF_RNO1);
                        cur_rno2 = read_u8(rdram, pl_addr + OFF_RNO2);
                        // Force fresh-entry detection when canceling skill -> same skill.
                        st.prev_rno1 = 0xFFu;
                    }

                    // Step B: Boss Charge-Up interception for Unique Skills (21..30) and Basara Art (31).
                    // Never triggers for Guard (rno1 == 2).
                    if (g_boss_charge_enabled.load(std::memory_order_relaxed) &&
                        is_boss_charge_target_rno(cur_rno1) &&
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
                            st.pending_action_rno1 = cur_rno1;
                            st.pending_ryuha_slot = read_u8(rdram, pl_addr + OFF_RYUHA_SLOT) & 1u;
                            st.charge_elapsed_frames = 0u;

                            call_guest_helper(rdram, ctx, runtime, g_orig_del_atk_effect, ADDR_DEL_ATK_EFFECT, pl_addr);
                            write_u8(rdram, pl_addr + OFF_RNO1, ACTION_TAME);
                            write_u8(rdram, pl_addr + OFF_RNO2, 0u);
                            cur_rno1 = ACTION_TAME;
                            cur_rno2 = 0u;
                            g_boss_charges_count.fetch_add(1u, std::memory_order_relaxed);
                        }
                    }

                    st.prev_rno1 = cur_rno1;
                }
            }

            // Tail-call original r0_move so SN-REL overlay unwinding remains 100% intact.
            g_orig_r0_move(rdram, ctx, runtime);
        }

        // Hook 3: cPl::r1_Tame() @ 0x001E3048
        // Tunes duration, triggers voice shout if selected, maintains hyper-armor, and queues transition.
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

            const bool is_init_frame = (read_u8(rdram, pl_addr + OFF_RNO2) == 0u);
            g_orig_r1_tame(rdram, ctx, runtime);

            if (ctx->pc != orig_ra)
                return;

            if (is_init_frame)
            {
                const int dur = std::clamp(g_charge_duration_frames.load(std::memory_order_relaxed), 6, 120);
                write_u16(rdram, pl_addr + OFF_TAME_TIMER, static_cast<uint16_t>(dur));

                const int vmode = g_voice_mode.load(std::memory_order_relaxed);
                if (vmode == VOICE_MODE_BOSS_SE_AND_SHOUT || vmode == VOICE_MODE_SHOUT_ONLY)
                {
                    trigger_character_charge_shout(rdram, ctx, runtime, pl_addr, pending_rno1, shout_idx);
                    std::lock_guard<std::mutex> lock(g_state_mutex);
                    auto it = g_player_states.find(pl_addr & PS2_RAM_MASK);
                    if (it != g_player_states.end())
                        ++it->second.shout_toggle;
                }
            }

            if (g_hyper_armor_enabled.load(std::memory_order_relaxed))
            {
                write_u16(rdram, pl_addr + OFF_POISE_TIMER, 20u);
            }

            // When r1_Tame finishes its countdown it writes rno1 = 0; immediately hand off to queued skill/Basara.
            const uint8_t after_rno1 = read_u8(rdram, pl_addr + OFF_RNO1);
            if (after_rno1 == ACTION_WAIT && pending_rno1 != 0u)
            {
                std::lock_guard<std::mutex> lock(g_state_mutex);
                Player_Mod_State &st = get_player_state_locked(pl_addr);
                clear_custom_charge_locked(st);
                st.bypass_charge_once = true;
                st.bypass_action_rno1 = pending_rno1;
                st.prev_rno1 = ACTION_TAME;

                if (is_unique_skill_rno(pending_rno1))
                {
                    write_u8(rdram, pl_addr + OFF_RYUHA_SLOT, pending_slot);
                    write_u8(rdram, pl_addr + OFF_RYUHA_LAST_SLOT, pending_slot);
                }
                write_u8(rdram, pl_addr + OFF_RNO1, pending_rno1);
                write_u8(rdram, pl_addr + OFF_RNO2, 0u);
            }
        }

        // Hook 4: cPl::ckSuperArmor() @ 0x001F7FF8
        // Uses Capcom's native super-armor bit (cPl + 0x7A0 bit 0x40000) during custom Boss Charge-Up
        // so hits still deal normal damage and hit-sparks without knocking back or interrupting the player.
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

        bool should_unlock_native_cancel(const uint8_t *rdram, uint32_t pl_addr)
        {
            if (!g_action_cancel_enabled.load(std::memory_order_relaxed))
                return false;
            if (!is_human_player(rdram, pl_addr) || is_player_dead(rdram, pl_addr))
                return false;

            const uint8_t cur_rno1 = read_u8(rdram, pl_addr + OFF_RNO1);
            if (cur_rno1 != ACTION_L_ATTACK && !is_unique_skill_rno(cur_rno1))
                return false;

            const int grace = std::clamp(g_cancel_grace_frames.load(std::memory_order_relaxed), 0, 30);
            std::lock_guard<std::mutex> lock(g_state_mutex);
            auto it = g_player_states.find(pl_addr & PS2_RAM_MASK);
            if (it == g_player_states.end())
                return false;
            return static_cast<int>(it->second.action_elapsed_frames) >= grace;
        }

        void hook_seq_cancel_atk_0x1fd9f8(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t pl_addr = GPR_U32(ctx, 4);
            if (should_unlock_native_cancel(rdram, pl_addr))
            {
                SET_GPR_S32(ctx, 2, 1);
                ctx->pc = GPR_U32(ctx, 31);
                return;
            }
            if (g_orig_seq_cancel_atk)
                g_orig_seq_cancel_atk(rdram, ctx, runtime);
            else
                ctx->pc = GPR_U32(ctx, 31);
        }

        void hook_seq_cancel_norm_0x1fda08(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t pl_addr = GPR_U32(ctx, 4);
            if (should_unlock_native_cancel(rdram, pl_addr))
            {
                SET_GPR_S32(ctx, 2, 1);
                ctx->pc = GPR_U32(ctx, 31);
                return;
            }
            if (g_orig_seq_cancel_norm)
                g_orig_seq_cancel_norm(rdram, ctx, runtime);
            else
                ctx->pc = GPR_U32(ctx, 31);
        }

        void hook_seq_cancel_high_0x1fda18(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t pl_addr = GPR_U32(ctx, 4);
            if (should_unlock_native_cancel(rdram, pl_addr))
            {
                SET_GPR_S32(ctx, 2, 1);
                ctx->pc = GPR_U32(ctx, 31);
                return;
            }
            if (g_orig_seq_cancel_high)
                g_orig_seq_cancel_high(rdram, ctx, runtime);
            else
                ctx->pc = GPR_U32(ctx, 31);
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
                else if (key == "action_cancel_enabled")
                    cfg.action_cancel_enabled = (iv != 0);
                else if (key == "charge_duration_frames")
                    cfg.charge_duration_frames = std::clamp(iv, 6, 120);
                else if (key == "cancel_grace_frames")
                    cfg.cancel_grace_frames = std::clamp(iv, 0, 30);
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

        out << "# Sengoku Basara 2: Heroes - Boss Mode & Fluid Cancel Mod\n";
        out << "basara_full_grants_drive=" << (cfg.basara_full_grants_drive ? 1 : 0) << "\n";
        out << "boss_charge_enabled=" << (cfg.boss_charge_enabled ? 1 : 0) << "\n";
        out << "hyper_armor_enabled=" << (cfg.hyper_armor_enabled ? 1 : 0) << "\n";
        out << "action_cancel_enabled=" << (cfg.action_cancel_enabled ? 1 : 0) << "\n";
        out << "charge_duration_frames=" << cfg.charge_duration_frames << "\n";
        out << "cancel_grace_frames=" << cfg.cancel_grace_frames << "\n";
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
        cfg.action_cancel_enabled = g_action_cancel_enabled.load(std::memory_order_relaxed);
        cfg.charge_duration_frames = g_charge_duration_frames.load(std::memory_order_relaxed);
        cfg.cancel_grace_frames = g_cancel_grace_frames.load(std::memory_order_relaxed);
        cfg.voice_mode = g_voice_mode.load(std::memory_order_relaxed);
        return cfg;
    }

    void set_config(const Boss_Mod_Config &cfg)
    {
        g_basara_full_grants_drive.store(cfg.basara_full_grants_drive, std::memory_order_relaxed);
        g_boss_charge_enabled.store(cfg.boss_charge_enabled, std::memory_order_relaxed);
        g_hyper_armor_enabled.store(cfg.hyper_armor_enabled, std::memory_order_relaxed);
        g_action_cancel_enabled.store(cfg.action_cancel_enabled, std::memory_order_relaxed);
        g_charge_duration_frames.store(std::clamp(cfg.charge_duration_frames, 6, 120), std::memory_order_relaxed);
        g_cancel_grace_frames.store(std::clamp(cfg.cancel_grace_frames, 0, 30), std::memory_order_relaxed);
        g_voice_mode.store(std::clamp(cfg.voice_mode, 0, 2), std::memory_order_relaxed);
    }

    Boss_Mod_Telemetry get_telemetry()
    {
        Boss_Mod_Telemetry t{};
        t.drive_grants_count = g_drive_grants_count.load(std::memory_order_relaxed);
        t.boss_charges_count = g_boss_charges_count.load(std::memory_order_relaxed);
        t.action_cancels_count = g_action_cancels_count.load(std::memory_order_relaxed);
        t.hooked_count = g_hooked_count.load(std::memory_order_relaxed);
        return t;
    }

    int apply_overrides(PS2Runtime &runtime)
    {
        load_config();

        {
            std::lock_guard<std::mutex> lock(g_state_mutex);
            g_player_states.clear();
        }

        // Resolve pure helper targets (not replaced, only invoked by our hooks).
        g_orig_basara_dama_lv_up = lookup_orig_fn(ADDR_BASARA_DAMA_LV_UP);
        g_orig_del_atk_effect = lookup_orig_fn(ADDR_DEL_ATK_EFFECT);
        g_orig_reset_wep_move = lookup_orig_fn(ADDR_RESET_WEP_MOVE);
        g_orig_play_voice = lookup_orig_fn(ADDR_PLAY_VOICE);

        int hooked = 0;
        auto bind_hook = [&](uint32_t pc,
                             PS2Runtime::RecompiledFunction &orig_out,
                             PS2Runtime::RecompiledFunction replacement)
        {
            orig_out = lookup_orig_fn(pc);
            if (orig_out && runtime.replaceFunction(pc, replacement))
                ++hooked;
        };

        bind_hook(ADDR_R0_MOVE, g_orig_r0_move, &hook_r0_move_0x1db760);
        bind_hook(ADDR_R1_TAME, g_orig_r1_tame, &hook_r1_tame_0x1e3048);
        bind_hook(ADDR_CK_SUPER_ARMOR, g_orig_ck_super_armor, &hook_ck_super_armor_0x1f7ff8);
        bind_hook(ADDR_SP_ADD, g_orig_sp_add, &hook_sp_add_0x1f9848);
        bind_hook(ADDR_SEQ_CANCEL_BY_ATK, g_orig_seq_cancel_atk, &hook_seq_cancel_atk_0x1fd9f8);
        bind_hook(ADDR_SEQ_CANCEL_BY_NORM, g_orig_seq_cancel_norm, &hook_seq_cancel_norm_0x1fda08);
        bind_hook(ADDR_SEQ_CANCEL_HIGH_RANK, g_orig_seq_cancel_high, &hook_seq_cancel_high_0x1fda18);

        g_hooked_count.store(static_cast<uint32_t>(hooked), std::memory_order_relaxed);
        std::cerr << "[basara_boss_mod] SLPM_668.48: bound " << hooked << "/7 combat hooks"
                  << " (helpers: lvup=" << (g_orig_basara_dama_lv_up ? "ok" : "miss")
                  << ", delEff=" << (g_orig_del_atk_effect ? "ok" : "miss")
                  << ", rstWep=" << (g_orig_reset_wep_move ? "ok" : "miss")
                  << ", voice=" << (g_orig_play_voice ? "ok" : "miss") << ")"
                  << std::endl;
        return hooked;
    }
} // namespace basara::boss_mod
