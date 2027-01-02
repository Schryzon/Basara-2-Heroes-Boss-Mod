// SPDX-License-Identifier: GPL-3.0-or-later
// Boss Mode Mod for Sengoku Basara 2: Heroes PC Port (SLPM_668.48).
// Created 2026-12-29 by Schryzon, forked from krixsan/Sengoku-Basara-2-Heroes-Port-PC (PS2Recomp).
// Updated 2026-12-31: Added Maximum difficulty, Boss NPC form-change parity, and Kingdom Hearts-style R2 Lock-On.
#include "runtime/basara_boss_mod.h"

#include "Kernel/Stubs/CD.h"
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "runtime/basara_settings.h"
#include "runtime/host_archive_cache.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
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
            ADDR_CAMERA_NORMAL_MOVE = 0x0010AC90u,
            ADDR_CAMERA_UPDATE = 0x0010BEF0u,
            ADDR_CAMERA_SET_VIEW_POS = 0x0010BFF8u,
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
            ADDR_SET_PL_PAD_DATA = 0x001EA9A0u,
            ADDR_BASARA_DAMA_LV_UP = 0x001EB3A0u,
            ADDR_BASARA_DAMA_LV_UP_SUB = 0x001EB3F8u,
            ADDR_DM_CK = 0x001F6258u,
            ADDR_DMG_CALC = 0x001F7650u,
            ADDR_ADD_DMG_TO_GAUGE = 0x001F7B30u,
            ADDR_CK_SUPER_ARMOR = 0x001F7FF8u,
            ADDR_DEL_ATK_EFFECT = 0x001F87D8u,
            ADDR_BASARA_DAMA_START_CHECK = 0x001F8D48u,
            ADDR_SP_ADD = 0x001F9848u,
            ADDR_PL_SE_REQ_3D = 0x001FAED8u,
            ADDR_PL_RESURRECT_SUB = 0x001FBD28u,
            ADDR_PL_SP_COMBO_START = 0x001FC408u,
            ADDR_ROOM_VS_DEMO_MAIN = 0x002081F8u,
            ADDR_SND_SE_REQ_3D = 0x00218468u,
            ADDR_PLAY_VOICE = 0x00237608u,
            ADDR_CHECK_PAD = 0x00244698u,
            ADDR_GLOBAL_CAM_LIST = 0x00305A70u,
            ADDR_GLOBAL_CAM_IDX = 0x00305A78u,
            ADDR_ALLOC_FILENAME = 0x003C35A0u,
            ADDR_GLOBAL_EM_CTRL = 0x004BFD40u,
            ADDR_GLOBAL_C_GAME = 0x004DEF80u,
            ADDR_GLOBAL_C_SND_SE = 0x0052E8E0u,
            ADDR_GLOBAL_C_VOICE = 0x0052FDA8u,
            ADDR_RAW_PAD_P1 = 0x00543970u,
            ADDR_RAW_PAD_P2 = 0x005439C4u,
            ADDR_GLOBAL_C_MEMORY = 0x0055A7C0u,
            ADDR_GLOBAL_PAD_CHECK = 0x0055B480u,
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

        // Verified cPl / cEnemyHuman struct field offsets (SLPM_668.48).
        // NOTE: cObj + 0x14 is rotY; cObj + 0x240..0x24C is model RGBA color tint (NEVER write yaw to +0x244!).
        enum Player_Offset : uint32_t
        {
            OFF_ROT_Y = 0x014u,
            OFF_MOT_PACK = 0x1C8u,
            OFF_SEQ_PACK = 0x1CCu,
            OFF_POS_X = 0x230u,
            OFF_POS_Y = 0x234u,
            OFF_POS_Z = 0x238u,
            OFF_RNO1 = 0x4E5u,
            OFF_RNO2 = 0x4E6u,
            OFF_FLAGS_4F0 = 0x4F0u,
            OFF_HP = 0x4F8u,
            OFF_TEAM_500 = 0x500u,
            OFF_VOICE_PL_ID_544 = 0x544u,
            OFF_HP_MAX = 0x564u,
            OFF_POISE_TIMER = 0x670u,
            OFF_UNTARGETABLE_69B = 0x69Bu,
            OFF_HEIGHT_6BC = 0x6BCu,
            OFF_HIT_FLAG_6D0 = 0x6D0u,
            OFF_GROUP_INFO_PTR = 0x704u,
            OFF_ENEMY_FLAGS_798 = 0x798u,
            OFF_STATUS_7A0 = 0x7A0u,
            OFF_STATUS_7A8 = 0x7A8u,
            OFF_STATUS_7B0 = 0x7B0u,
            OFF_FORM_FLAGS_7C8 = 0x7C8u,
            OFF_TAME_TIMER = 0x7FCu,
            OFF_RYUHA_SLOT = 0x88Au,
            OFF_RYUHA_LAST_SLOT = 0x88Cu,
            OFF_PAD_NO = 0x89Cu,
            OFF_PAD_BUF_8A4 = 0x8A4u,
            OFF_PAD_BUF_8A8 = 0x8A8u,
            OFF_PAD_BUF_8AC = 0x8ACu,
            OFF_PAD_HELD = 0x8B0u,
            OFF_PAD_PREV = 0x8B4u,
            OFF_PAD_TRIG = 0x8B8u,
            OFF_JOY_WORK_PTR = 0x8C0u,
            OFF_BASARA_CUR = 0x9B4u,
            OFF_BASARA_MAX = 0x9BCu,
            OFF_BASARA_EXT_MAX = 0x9C0u,
            OFF_BASARA_EXT_CUR = 0x9C4u,
            OFF_PL_ID = 0xA36u,
            OFF_DRIVE_CUR = 0xA3Du,
            OFF_DRIVE_MAX = 0xA3Eu,
            OFF_DRIVE_TIMER = 0xA40u,
            OFF_FORM_TIMER_B20 = 0xB20u,
            OFF_MOTONARI_TIMER_B2C = 0xB2Cu
        };

        // Verified cCamera struct offsets (SLPM_668.48).
        enum Camera_Offset : uint32_t
        {
            CAM_OFF_SCREEN_MAT = 0x630u,
            CAM_OFF_RECENTER_REQ = 0x6ECu,
            CAM_OFF_OWNER_PL = 0x94Cu,
            CAM_OFF_FOLLOW_OBJ = 0x950u,
            CAM_OFF_LOOK_AT = 0xAD0u,
            CAM_OFF_EYE_POS = 0xAF0u,
            CAM_OFF_ROT_X = 0xB10u,
            CAM_OFF_ROT_Y = 0xB14u,
            CAM_OFF_MODE_C5C = 0xC5Cu,
            CAM_OFF_RECENTER_TWEEN = 0xC98u
        };

        constexpr uint32_t OFF_ROOM_BOSS_SE_BANK = 0xC4Cu;
        constexpr uint32_t OFF_EM_CTRL_LIST_BASE = 0x9860u;
        constexpr uint32_t OFF_GROUP_LEADER_PTR = 0x3Cu;
        constexpr uint32_t OFF_JOY_LX = 0x48u;
        constexpr uint32_t OFF_JOY_LY = 0x49u;
        constexpr uint32_t OFF_JOY_RX = 0x4Au;
        constexpr uint32_t OFF_JOY_RY = 0x4Bu;
        constexpr uint32_t MAX_CSE_BANK_SLOTS = 64u;
        constexpr uint32_t FLAG_PLAYER_MASK = 0x00000003u;
        constexpr uint32_t FLAG_DEAD_4F0 = 0x00000100u;
        constexpr uint32_t FLAG_EM_OFFICER_4F0 = 0x00010000u;
        constexpr uint32_t FLAG_EM_BOSS_4F0 = 0x000C0000u;
        // Exact union of Capcom's cEmCtrl::EmSearchNear skip mask (0x01104080), DEAD (0x00000100),
        // and cEnemy::check_Tama projectiles (0x18800000). Deliberately excludes 0x00010000 (Officers/Bosses)
        // and 0x000C0003 (Warlord Bosses / enemy cPl).
        constexpr uint32_t FLAG_EM_SKIP_4F0 = 0x19904180u;
        constexpr uint32_t ADDR_GLOBAL_PL_CTRL = 0x0053C610u;
        constexpr uint32_t GROUP_OFF_EM_ID = 0x10u;
        constexpr uint32_t GROUP_BOSS_EM_ID_MIN = 1134u;
        constexpr uint32_t GROUP_BOSS_EM_ID_MAX = 1165u;
        constexpr uint32_t FLAG_ENEMY_INACTIVE_798 = 0x00000002u;
        constexpr uint32_t FLAG_DEAD_7A8 = 0x20000000u;
        constexpr uint32_t FLAG_AIRBORNE_7A8 = 0x00000200u;
        constexpr uint32_t FLAG_DRIVE_ACTIVE_7A8 = 0x00800000u;
        constexpr uint32_t FLAG_SP_LOCK_7A0 = 0x00001000u;
        constexpr uint32_t FLAG_SP_LOCK_7A8 = 0x00001040u;
        constexpr uint32_t FLAG_SUPER_ARMOR_7A0 = 0x00040000u;
        constexpr uint32_t FLAG_GUARD_LOCK_7B0 = 0x00000040u;
        constexpr uint32_t PAD_BUF_SKILL_BIT = 0x00000001u;
        constexpr uint32_t PAD_BUF_BASARA_BIT = 0x00000020u;
        constexpr uint32_t RAW_PAD_R2_BIT = 0x00000002u;
        constexpr uint32_t PAD_MASK_R2_CAM = 0x00000402u;
        constexpr uint32_t PAD_MASK_SKILL = 0x00000010u;
        constexpr uint32_t PAD_MASK_BASARA = 0x00000020u;
        constexpr uint32_t PAD_MASK_ATTACK_TRIG = 0x000000B0u;
        constexpr uint32_t PAD_MASK_DPAD_RIGHT = 0x00002000u;
        constexpr uint32_t PAD_MASK_DPAD_LEFT = 0x00008000u;
        constexpr uint32_t PAD_MEANING_LEFT = 2u;
        constexpr uint32_t PAD_MEANING_RIGHT = 3u;
        constexpr uint32_t PAD_MEANING_R2_CAM = 13u;
        constexpr uint32_t RA_DM_CK_DRIVE_RESURRECT = 0x001F6B30u;
        constexpr uint32_t RA_DM_CK_ONESHOT_RESURRECT = 0x001F6B4Cu;
        constexpr uint32_t RA_PL_GAUGE_RED_HP_AUTO = 0x001E8E78u; // plGaugeCalc -> spAdd (vanilla Red-HP passive auto-fill)
        constexpr uint32_t RA_PL_GAUGE_EQ_AUTO = 0x001E8E8Cu;     // plGaugeCalc -> spAdd (get_EqAddGauge passive gear fill)

        // Character IDs with hit-canceled forms/buffs (Sasuke=9 and Kasuga=15 intentionally excluded for Utsusemi).
        constexpr uint16_t PL_ID_MASAMUNE = 1u;
        constexpr uint16_t PL_ID_NOBUNAGA = 3u;
        constexpr uint16_t PL_ID_MITSUHIDE = 4u;
        constexpr uint16_t PL_ID_RANMARU = 10u;
        constexpr uint16_t PL_ID_MOTONARI = 24u;

        // Lock-On geometry and feel tuning constants.
        // Basara 2 world scale is decimeters (10 units = 1 meter; human height at +0x6BC is 18.0f = 1.8m).
        constexpr float PI_F = 3.14159265358979323846f;
        constexpr float LOCK_ON_DEFAULT_HEIGHT = 18.0f;
        constexpr float LOCK_ON_CHEST_HEIGHT_FRAC = 0.56f;
        constexpr float LOCK_ON_HEAD_HEIGHT_FRAC = 1.18f;
        constexpr float LOCK_ON_ACQUIRE_RANGE = 220.0f;       // ~22m active combat zone
        constexpr float LOCK_ON_BOSS_ONSCREEN_RANGE = 300.0f; // ~30m extended range ONLY for on-screen Bosses
        constexpr float LOCK_ON_CYCLE_RANGE = 250.0f;         // ~25m D-Pad Left/Right target cycling pool
        constexpr float LOCK_ON_LEASH_RANGE = 380.0f;         // ~38m leash before auto-reacquire/release
        constexpr float LOCK_ON_CLOSE_MELEE_RANGE = 110.0f;   // ~11m close brawl radius (always eligible)
        constexpr float LOCK_ON_CAM_LERP = 0.16f;
        constexpr float LOCK_ON_CAM_MAX_STEP = 0.10f;
        constexpr float LOCK_ON_CAM_DEADZONE = 0.008f;
        constexpr int LOCK_ON_RSTICK_THRESHOLD = 52;
        constexpr int LOCK_ON_RSTICK_BREAK_FRAMES = 14;
        constexpr uint32_t LOCK_ON_MAX_ENEMY_WALK = 256u;
        constexpr uint16_t RAW_PAD_START = 0x0800u;
        constexpr uint16_t RAW_PAD_DPAD_LEFT = 0x8000u;
        constexpr uint16_t RAW_PAD_DPAD_RIGHT = 0x2000u;
        constexpr uint32_t ROOM_OFF_INIT_STEP = 0xC04u;
        constexpr uint32_t ROOM_OFF_INIT_SUB = 0xC08u;
        constexpr uint32_t ROOM_OFF_VS_TIMER = 0x1494u;

        // Verified Capcom red-HP threshold (cPl::ck_Moribund @ 0x001FB9A8: HP <= 5000).
        constexpr int32_t RED_HP_THRESHOLD = 5000;
        constexpr int32_t AUTO_SP_LOW_HP_RATE = 10;   // Steady recovery at low HP threshold
        constexpr int32_t AUTO_SP_RED_HP_BONUS = 15;  // Added on top of vanilla +15 SP/f -> 30 SP/f total

        constexpr uint32_t MAGIC_PMK = 0x006B6D70u;  // "pmk\0"
        constexpr uint32_t MAGIC_PKMT = 0x744D6B70u; // "pkMt"
        constexpr uint32_t MAGIC_PKSQ = 0x71536B70u; // "pkSq"
        constexpr uint32_t MAGIC_MTN = 0x6E744D23u;  // "#Mtn"
        constexpr uint32_t MAGIC_HEAD = 0x64616548u; // "Head"
        constexpr uint32_t MAGIC_PROG = 0x676F7250u; // "Prog"
        constexpr uint32_t MAGIC_SMPL = 0x6C706D53u; // "Smpl"
        constexpr uint32_t MAGIC_VAGI = 0x69676156u; // "Vagi"
        constexpr uint32_t BOSS_MOT_FID_BASE = 728u;
        constexpr uint32_t STAGE_HEAD_FID_MIN = 2081u;
        constexpr uint32_t STAGE_HEAD_FID_MAX = 2439u;
        constexpr uint32_t BOSS_VOICE_PROG_DEATH = 21u;   // se_id = 200 + pl_id (defeat / death voice)
        constexpr uint32_t BOSS_VOICE_PROG_CHARGE = 22u;  // se_id = 239 + pl_id (cPl::r1_Tame charge cry)
        constexpr uint32_t BOSS_VOICE_KEY_BASE = 12u;
        constexpr uint32_t BOSS_VOICE_MIN_BYTES = 512u;
        constexpr uint32_t HOST_AUDIO_SAMPLE_RATE = 48000u;
        constexpr uint32_t TAME_MOT_SLOT = 97u;
        constexpr uint32_t SYNTH_PACK_SLOTS = 98u;
        constexpr uint32_t SYNTH_PACK_BYTES = 8u + SYNTH_PACK_SLOTS * 4u; // 400 bytes (16-byte aligned)

        constexpr uint32_t VOICE_CATEGORY_DRIVE = 7u;
        constexpr uint32_t VOICE_CATEGORY_PROVOKE = 8u;
        constexpr uint32_t VOICE_FORCE_PRIORITY_FLAG = 0x08u;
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
            bool pending_timer_override = false;
            bool bypass_charge_once = false;
            bool extreme_circle_taunt_req = false;
            bool drive_granted_for_full_bar = false;
            bool drive_basara_drained_this_activation = false;
            bool prev_drive_active = false;
            bool prev_in_death_anim = false;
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

        struct Boss_Voice_Locator
        {
            uint32_t bd_fid = 0u;
            uint32_t vag_off = 0u;
            uint32_t vag_sz = 0u;
            uint32_t vag_rate = 0u;
            uint8_t prog = 0u;
            bool valid = false;
        };

        struct Active_Host_Voice
        {
            uint32_t pl_addr = 0u;
            std::shared_ptr<const std::vector<int16_t>> pcm_48k;
            size_t cursor = 0u;
        };

        struct Lock_On_State
        {
            bool active = false;
            uint32_t owner_pl = 0u;
            uint32_t target_enemy = 0u;
            uint8_t target_tier = TARGET_TIER_SOLDIER;
            int rstick_hold_frames = 0;
            uint32_t switch_seq = 0u;
            uint64_t frame_counter = 0u;
            uint64_t last_steer_frame = UINT64_MAX;
            bool yaw_calibrated = false;
            float yaw_sign = 1.0f;
            float yaw_offset = 0.0f;
            bool smooth_yaw_init = false;
            float smooth_yaw = 0.0f;
            uint16_t prev_raw_pad_held = 0u;
        };

        struct Lock_On_Candidate
        {
            uint32_t enemy_addr = 0u;
            uint8_t tier = TARGET_TIER_SOLDIER;
            float dist = 0.0f;
            float sx_norm = 0.5f;
            float sy_norm = 0.5f;
            float sort_key = 0.0f;
            bool on_screen = false;
        };

        std::atomic<bool> g_basara_full_grants_drive{true};
        std::atomic<bool> g_boss_charge_enabled{true};
        std::atomic<bool> g_hyper_armor_enabled{true};
        std::atomic<bool> g_form_change_no_hit_cancel{true};
        std::atomic<bool> g_masamune_six_claws_guard{true};
        std::atomic<bool> g_lock_on_enabled{true};
        std::atomic<bool> g_skip_vs_preview_enabled{true};
        std::atomic<bool> g_unlock_all_enabled{true};
        std::atomic<int> g_boss_difficulty{DIFF_NORMAL};
        std::atomic<int> g_charge_duration_frames{30};
        std::atomic<int> g_voice_mode{VOICE_MODE_BOSS_CHARGE};
        std::atomic<uint32_t> g_activation_seq{1u};

        std::atomic<uint32_t> g_drive_grants_count{0u};
        std::atomic<uint32_t> g_boss_charges_count{0u};
        std::atomic<uint32_t> g_boss_mot_loaded_count{0u};
        std::atomic<uint32_t> g_boss_voices_loaded_count{0u};
        std::atomic<uint32_t> g_unlock_all_applied_count{0u};
        std::atomic<uint32_t> g_hooked_count{0u};

        thread_local bool t_in_mod_basara_drive_grant = false;

        std::mutex g_state_mutex;
        std::unordered_map<uint32_t, Player_Mod_State> g_player_states;
        std::unordered_map<uint64_t, Boss_Motion_Cache_Entry> g_boss_motion_cache;
        std::filesystem::path g_linkdata_afs_path;

        // Lock-On runtime state and thread-safe HUD snapshot for host Raylib presentation.
        std::mutex g_lock_on_mutex;
        Lock_On_State g_lock_on{};
        Lock_On_Hud_State g_lock_on_hud{};

        // VS battle preview Start-to-skip rising-edge state.
        std::mutex g_vs_preview_mutex;
        uint32_t g_vs_preview_last_room = 0u;
        uint32_t g_vs_preview_last_timer = 0u;
        bool g_vs_preview_seen_release = false;

        // Force-loaded PS2 ADPCM voice caches (Prog 22 charge cries + Prog 21 death lines) and host 48 kHz mixer state.
        std::mutex g_voice_cache_mutex;
        bool g_voice_index_built = false;
        std::array<Boss_Voice_Locator, 32> g_boss_charge_voice_index{};
        std::array<Boss_Voice_Locator, 32> g_boss_death_voice_index{};
        std::unordered_map<uint32_t, std::shared_ptr<const std::vector<int16_t>>> g_boss_charge_pcm_cache;
        std::unordered_map<uint32_t, std::shared_ptr<const std::vector<int16_t>>> g_boss_death_pcm_cache;

        std::mutex g_voice_play_mutex;
        std::vector<Active_Host_Voice> g_active_host_voices;
        std::atomic<uint32_t> g_active_host_voice_count{0u};

        // Hooked originals.
        PS2Runtime::RecompiledFunction g_orig_camera_normal_move = nullptr;
        PS2Runtime::RecompiledFunction g_orig_camera_update = nullptr;
        PS2Runtime::RecompiledFunction g_orig_camera_set_view_pos = nullptr;
        PS2Runtime::RecompiledFunction g_orig_game_r1_title = nullptr;
        PS2Runtime::RecompiledFunction g_orig_game_r1_player_select = nullptr;
        PS2Runtime::RecompiledFunction g_orig_set_save_from_card = nullptr;
        PS2Runtime::RecompiledFunction g_orig_r0_move = nullptr;
        PS2Runtime::RecompiledFunction g_orig_sub_move = nullptr;
        PS2Runtime::RecompiledFunction g_orig_r1_tame = nullptr;
        PS2Runtime::RecompiledFunction g_orig_pl_gauge_calc = nullptr;
        PS2Runtime::RecompiledFunction g_orig_set_pl_pad_data = nullptr;
        PS2Runtime::RecompiledFunction g_orig_basara_dama_lv_up = nullptr;
        PS2Runtime::RecompiledFunction g_orig_basara_dama_lv_up_sub = nullptr;
        PS2Runtime::RecompiledFunction g_orig_dm_ck = nullptr;
        PS2Runtime::RecompiledFunction g_orig_dmg_calc = nullptr;
        PS2Runtime::RecompiledFunction g_orig_add_dmg_to_gauge = nullptr;
        PS2Runtime::RecompiledFunction g_orig_ck_super_armor = nullptr;
        PS2Runtime::RecompiledFunction g_orig_basara_dama_start_check = nullptr;
        PS2Runtime::RecompiledFunction g_orig_sp_add = nullptr;
        PS2Runtime::RecompiledFunction g_orig_pl_resurrect_sub = nullptr;
        PS2Runtime::RecompiledFunction g_orig_pl_sp_combo_start = nullptr;
        PS2Runtime::RecompiledFunction g_orig_room_vs_demo_main = nullptr;

        // Pure static helpers (never replaced, only invoked by our hooks).
        PS2Runtime::RecompiledFunction g_fn_get_p_room = nullptr;
        PS2Runtime::RecompiledFunction g_fn_mem_alloc = nullptr;
        PS2Runtime::RecompiledFunction g_fn_mtn_offset_to_phys = nullptr;
        PS2Runtime::RecompiledFunction g_fn_get_pl_id = nullptr;
        PS2Runtime::RecompiledFunction g_fn_del_atk_effect = nullptr;
        PS2Runtime::RecompiledFunction g_fn_pl_se_req_3d = nullptr;
        PS2Runtime::RecompiledFunction g_fn_snd_se_req_3d = nullptr;
        PS2Runtime::RecompiledFunction g_fn_play_voice = nullptr;
        PS2Runtime::RecompiledFunction g_fn_check_pad = nullptr;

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

        inline int8_t read_s8(const uint8_t *rdram, uint32_t addr)
        {
            return static_cast<int8_t>(rdram[addr & PS2_RAM_MASK]);
        }

        inline float read_f32(const uint8_t *rdram, uint32_t addr)
        {
            float v = 0.0f;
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

        inline void write_f32(uint8_t *rdram, uint32_t addr, float v)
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
                              static_cast<int>(DIFF_MAXIMUM));
        }

        inline bool is_hard_or_higher(int diff)
        {
            return diff == DIFF_HARD || diff == DIFF_EXTREME || diff == DIFF_MAXIMUM;
        }

        inline bool is_extreme_or_maximum(int diff)
        {
            return diff == DIFF_EXTREME || diff == DIFF_MAXIMUM;
        }

        inline bool is_maximum_active()
        {
            return is_boss_mod_active() && (active_difficulty() == DIFF_MAXIMUM);
        }

        inline uint8_t get_drive_stock_cap_for_diff(int diff)
        {
            return (diff == DIFF_EASY) ? 3u : 1u;
        }

        inline bool is_kill_drive_blocked(int diff)
        {
            return is_boss_mod_active() && is_hard_or_higher(diff);
        }

        inline bool is_protected_form_active(const uint8_t *rdram, uint32_t pl_addr)
        {
            const uint16_t pl_id = read_u16(rdram, pl_addr + OFF_PL_ID);
            const uint32_t f7c8 = read_u32(rdram, pl_addr + OFF_FORM_FLAGS_7C8);
            switch (pl_id)
            {
            case PL_ID_MASAMUNE:
                return ((f7c8 & 0x00000004u) != 0u) && (read_u16(rdram, pl_addr + OFF_FORM_TIMER_B20) > 0u);
            case PL_ID_NOBUNAGA:
                return (f7c8 & 0x00000100u) != 0u;
            case PL_ID_MITSUHIDE:
                return (f7c8 & 0x00002000u) != 0u;
            case PL_ID_RANMARU:
                return (f7c8 & 0x00000020u) != 0u;
            case PL_ID_MOTONARI:
                return ((f7c8 & 0x00000020u) != 0u) && (read_u32(rdram, pl_addr + OFF_MOTONARI_TIMER_B2C) > 0u);
            default:
                return false;
            }
        }

        // Clears the hit-taken flag (cPl + 0x6D0) strictly for protected form-change / buff states
        // so hits and knockbacks do not cancel them early (matches Boss NPC roku_check parity).
        inline void clear_hit_flag_if_protected_form(uint8_t *rdram, uint32_t pl_addr)
        {
            if (!is_boss_mod_active() || !g_form_change_no_hit_cancel.load(std::memory_order_relaxed))
                return;
            if (!is_human_player(rdram, pl_addr))
                return;
            if (!is_protected_form_active(rdram, pl_addr))
                return;

            write_u8(rdram, pl_addr + OFF_HIT_FLAG_6D0, 0u);
        }

        // Clears Masamune's Six-Claws guard-lock flag (cPl + 0x7B0 bit 0x40), matching Boss NPC Masamune.
        inline void unlock_masamune_six_claws_guard(uint8_t *rdram, uint32_t pl_addr)
        {
            if (!is_boss_mod_active() || !g_masamune_six_claws_guard.load(std::memory_order_relaxed))
                return;
            if (!is_human_player(rdram, pl_addr))
                return;
            if (read_u16(rdram, pl_addr + OFF_PL_ID) != PL_ID_MASAMUNE)
                return;
            if ((read_u32(rdram, pl_addr + OFF_FORM_FLAGS_7C8) & 0x00000004u) == 0u)
                return;

            const uint32_t f7b0 = read_u32(rdram, pl_addr + OFF_STATUS_7B0);
            if ((f7b0 & FLAG_GUARD_LOCK_7B0) != 0u)
                write_u32(rdram, pl_addr + OFF_STATUS_7B0, f7b0 & ~FLAG_GUARD_LOCK_7B0);
        }

        inline float wrap_angle_pi(float a)
        {
            while (a > PI_F)
                a -= 2.0f * PI_F;
            while (a < -PI_F)
                a += 2.0f * PI_F;
            return a;
        }

        inline uint32_t get_active_camera_addr(const uint8_t *rdram)
        {
            const uint32_t cam_idx = read_u32(rdram, ADDR_GLOBAL_CAM_IDX);
            if (cam_idx >= 4u)
                return 0u;
            const uint32_t cam_addr = read_u32(rdram, ADDR_GLOBAL_CAM_LIST + cam_idx * 4u);
            return is_valid_guest_ptr(cam_addr, 0xD00u) ? cam_addr : 0u;
        }

        void reset_lock_on_state()
        {
            std::lock_guard<std::mutex> lock(g_lock_on_mutex);
            g_lock_on.active = false;
            g_lock_on.owner_pl = 0u;
            g_lock_on.target_enemy = 0u;
            g_lock_on.target_tier = TARGET_TIER_SOLDIER;
            g_lock_on.rstick_hold_frames = 0;
            g_lock_on.smooth_yaw_init = false;
            g_lock_on.last_steer_frame = UINT64_MAX;
            g_lock_on_hud = Lock_On_Hud_State{};
        }

        inline float get_enemy_height(const uint8_t *rdram, uint32_t enemy_addr)
        {
            const float h = read_f32(rdram, enemy_addr + OFF_HEIGHT_6BC);
            if (std::isfinite(h) && h >= 6.0f && h <= 80.0f)
                return h;
            return LOCK_ON_DEFAULT_HEIGHT;
        }

        inline uint16_t get_enemy_boss_pl_id(const uint8_t *rdram, uint32_t enemy_addr, uint8_t tier)
        {
            if (tier != TARGET_TIER_BOSS)
                return 0xFFFFu;

            if (is_valid_guest_ptr(enemy_addr, OFF_PL_ID + 2u))
            {
                const uint16_t pid_a36 = read_u16(rdram, enemy_addr + OFF_PL_ID);
                if (pid_a36 < 32u)
                    return pid_a36;
            }

            if (is_valid_guest_ptr(enemy_addr, OFF_VOICE_PL_ID_544 + 4u))
            {
                const uint32_t pid_544 = read_u32(rdram, enemy_addr + OFF_VOICE_PL_ID_544);
                if (pid_544 < 32u)
                    return static_cast<uint16_t>(pid_544);
            }

            return 0xFFFFu;
        }

        uint8_t classify_enemy_tier(const uint8_t *rdram, uint32_t enemy_addr)
        {
            const uint32_t flags_4f0 = read_u32(rdram, enemy_addr + OFF_FLAGS_4F0);
            if ((flags_4f0 & (FLAG_EM_BOSS_4F0 | FLAG_PLAYER_MASK)) != 0u)
                return TARGET_TIER_BOSS;

            const uint32_t group_ptr = read_u32(rdram, enemy_addr + OFF_GROUP_INFO_PTR);
            if (is_valid_guest_ptr(group_ptr, 0x48u))
            {
                const uint32_t em_id = read_u32(rdram, group_ptr + GROUP_OFF_EM_ID);
                if (em_id >= GROUP_BOSS_EM_ID_MIN && em_id <= GROUP_BOSS_EM_ID_MAX)
                    return TARGET_TIER_BOSS;
            }

            if ((flags_4f0 & FLAG_EM_OFFICER_4F0) != 0u)
                return TARGET_TIER_OFFICER;

            if (is_valid_guest_ptr(group_ptr, 0x48u))
            {
                const uint32_t leader_ptr = read_u32(rdram, group_ptr + OFF_GROUP_LEADER_PTR);
                if ((leader_ptr & PS2_RAM_MASK) == (enemy_addr & PS2_RAM_MASK))
                    return TARGET_TIER_OFFICER;
            }
            return TARGET_TIER_SOLDIER;
        }

        bool project_world_to_screen_norm(const uint8_t *rdram,
                                          uint32_t cam_addr,
                                          float wx,
                                          float wy,
                                          float wz,
                                          float &sx_norm_out,
                                          float &sy_norm_out)
        {
            sx_norm_out = 0.5f;
            sy_norm_out = 0.5f;
            if (!is_valid_guest_ptr(cam_addr, 0xD00u))
                return false;

            float m[16]{};
            std::memcpy(m, rdram + ((cam_addr + CAM_OFF_SCREEN_MAT) & PS2_RAM_MASK), sizeof(m));

            const float cx = m[0] * wx + m[4] * wy + m[8] * wz + m[12];
            const float cy = m[1] * wx + m[5] * wy + m[9] * wz + m[13];
            const float cw = m[3] * wx + m[7] * wy + m[11] * wz + m[15];
            if (!(cw > 1.0f) || !std::isfinite(cw))
                return false;

            const float inv_w = 1.0f / cw;
            const float sx_43 = ((cx * inv_w) - 1792.0f) / 512.0f;
            const float sy_43 = ((cy * inv_w) - 1936.0f) / 224.0f;

            // Match basaraProjMatrix_0x10D570 Hor+ widescreen & FOV scaling so reticle tracks dead-center in all aspects.
            const float ws_scale = basara::settings::widescreenHorizontalScale();
            const float fov_scale = basara::settings::cameraFovScale();
            sx_norm_out = 0.5f + (sx_43 - 0.5f) * ws_scale * fov_scale;
            sy_norm_out = 0.5f + (sy_43 - 0.5f) * fov_scale;
            return std::isfinite(sx_norm_out) && std::isfinite(sy_norm_out);
        }

        bool is_valid_lock_target(const uint8_t *rdram,
                                  uint32_t pl_addr,
                                  uint32_t enemy_addr,
                                  float max_range,
                                  float &dist_out)
        {
            dist_out = 0.0f;
            if (!is_valid_guest_ptr(enemy_addr, 0x7A0u))
                return false;
            if ((enemy_addr & PS2_RAM_MASK) == (pl_addr & PS2_RAM_MASK))
                return false;

            const uint32_t f798 = read_u32(rdram, enemy_addr + OFF_ENEMY_FLAGS_798);
            if ((f798 & FLAG_ENEMY_INACTIVE_798) != 0u)
                return false;

            const uint32_t f4f0 = read_u32(rdram, enemy_addr + OFF_FLAGS_4F0);
            if ((f4f0 & FLAG_EM_SKIP_4F0) != 0u)
                return false;

            if (read_u8(rdram, enemy_addr + OFF_UNTARGETABLE_69B) != 0u)
                return false;

            if (read_u8(rdram, enemy_addr + OFF_TEAM_500) == read_u8(rdram, pl_addr + OFF_TEAM_500))
                return false;

            const int32_t hp = read_s32(rdram, enemy_addr + OFF_HP);
            if (hp <= 0)
                return false;

            const float dx = read_f32(rdram, enemy_addr + OFF_POS_X) - read_f32(rdram, pl_addr + OFF_POS_X);
            const float dy = read_f32(rdram, enemy_addr + OFF_POS_Y) - read_f32(rdram, pl_addr + OFF_POS_Y);
            const float dz = read_f32(rdram, enemy_addr + OFF_POS_Z) - read_f32(rdram, pl_addr + OFF_POS_Z);
            const float dist_sq = dx * dx + dy * dy + dz * dz;
            if (!(dist_sq <= max_range * max_range) || !std::isfinite(dist_sq))
                return false;

            dist_out = std::sqrt(dist_sq);
            return true;
        }

        void collect_lock_candidates(const uint8_t *rdram,
                                     uint32_t pl_addr,
                                     uint32_t cam_addr,
                                     float max_range,
                                     std::vector<Lock_On_Candidate> &out)
        {
            out.clear();
            const uint32_t cam_idx = read_u32(rdram, ADDR_GLOBAL_CAM_IDX);
            const uint32_t head_slot = ADDR_GLOBAL_EM_CTRL + OFF_EM_CTRL_LIST_BASE + ((cam_idx & 3u) << 4u);
            uint32_t node = read_u32(rdram, head_slot);

            float eye_x = 0.0f;
            float eye_z = 0.0f;
            float fwd_x = 0.0f;
            float fwd_z = 1.0f;
            if (is_valid_guest_ptr(cam_addr, 0xD00u))
            {
                eye_x = read_f32(rdram, cam_addr + CAM_OFF_EYE_POS + 0u);
                eye_z = read_f32(rdram, cam_addr + CAM_OFF_EYE_POS + 8u);
                const float lx = read_f32(rdram, cam_addr + CAM_OFF_LOOK_AT + 0u);
                const float lz = read_f32(rdram, cam_addr + CAM_OFF_LOOK_AT + 8u);
                const float fx = lx - eye_x;
                const float fz = lz - eye_z;
                const float flen = std::sqrt(fx * fx + fz * fz);
                if (flen > 0.001f)
                {
                    fwd_x = fx / flen;
                    fwd_z = fz / flen;
                }
            }

            auto try_push_candidate = [&](uint32_t enemy_addr)
            {
                const uint32_t masked = enemy_addr & PS2_RAM_MASK;
                for (const Lock_On_Candidate &existing : out)
                {
                    if ((existing.enemy_addr & PS2_RAM_MASK) == masked)
                        return;
                }

                float dist = 0.0f;
                if (!is_valid_lock_target(rdram, pl_addr, enemy_addr, max_range, dist))
                    return;

                const float h = get_enemy_height(rdram, enemy_addr);
                const float ex = read_f32(rdram, enemy_addr + OFF_POS_X);
                const float ey = read_f32(rdram, enemy_addr + OFF_POS_Y) + h * LOCK_ON_CHEST_HEIGHT_FRAC;
                const float ez = read_f32(rdram, enemy_addr + OFF_POS_Z);

                float sx = 0.5f;
                float sy = 0.5f;
                const bool in_front = project_world_to_screen_norm(rdram, cam_addr, ex, ey, ez, sx, sy);
                const bool on_screen = in_front && (sx >= 0.02f && sx <= 0.98f && sy >= 0.02f && sy <= 0.98f);

                // Monotonic left-to-right horizontal angle relative to camera forward vector.
                const float to_x = ex - eye_x;
                const float to_z = ez - eye_z;
                const float cross_y = fwd_z * to_x - fwd_x * to_z;
                const float dot_f = fwd_x * to_x + fwd_z * to_z;
                const float rel_angle = std::atan2(cross_y, dot_f);

                Lock_On_Candidate cand{};
                cand.enemy_addr = enemy_addr;
                cand.tier = classify_enemy_tier(rdram, enemy_addr);
                cand.dist = dist;
                cand.sx_norm = sx;
                cand.sy_norm = sy;
                cand.sort_key = rel_angle;
                cand.on_screen = on_screen;
                out.push_back(cand);
            };

            // 1. Walk cEmCtrl active moving enemy list (Bosses, Mini-Bosses, Officers, and Soldiers).
            for (uint32_t steps = 0u; steps < LOCK_ON_MAX_ENEMY_WALK && is_valid_guest_ptr(node, 16u); ++steps)
            {
                const uint32_t enemy_addr = read_u32(rdram, node);
                const uint32_t next_node = read_u32(rdram, node + 8u);
                try_push_candidate(enemy_addr);
                if (next_node == node)
                    break;
                node = next_node;
            }

            // 2. Also inspect cPlCtrl slots (covers VS-mode enemy cPl opponents not in movingTbl).
            for (uint32_t slot = 0u; slot < 2u; ++slot)
            {
                const int8_t pl_idx = read_s8(rdram, ADDR_GLOBAL_PL_CTRL + 0x2C7u + slot);
                if (pl_idx < 0 || pl_idx >= 2)
                    continue;
                const uint32_t pl_sys = ADDR_GLOBAL_PL_CTRL + 0x2CCu + static_cast<uint32_t>(pl_idx) * 0x94u;
                const uint32_t other_pl = read_u32(rdram, pl_sys + 0x84u);
                if (other_pl != 0u)
                    try_push_candidate(other_pl);
            }
        }

        // Strict 3-tier priority target picker within active combat range:
        // Enemy Bosses (0) -> Officers (1) -> Normal Soldiers (2).
        // Strongly prefers visible on-screen or close-melee enemies so distant off-screen enemies
        // behind walls never hijack lock-on from enemies you are actively fighting.
        bool pick_priority_lock_target(const std::vector<Lock_On_Candidate> &candidates,
                                       Lock_On_Candidate &best_out)
        {
            if (candidates.empty())
                return false;

            auto is_in_primary_zone = [](const Lock_On_Candidate &c) -> bool
            {
                if (c.on_screen)
                {
                    const float limit = (c.tier == TARGET_TIER_BOSS)
                                            ? LOCK_ON_BOSS_ONSCREEN_RANGE
                                            : LOCK_ON_ACQUIRE_RANGE;
                    return c.dist <= limit;
                }
                return c.dist <= LOCK_ON_CLOSE_MELEE_RANGE;
            };

            bool has_primary = false;
            for (const Lock_On_Candidate &c : candidates)
            {
                if (is_in_primary_zone(c))
                {
                    has_primary = true;
                    break;
                }
            }

            uint8_t best_tier = TARGET_TIER_SOLDIER;
            bool any_eligible = false;
            for (const Lock_On_Candidate &c : candidates)
            {
                if (has_primary && !is_in_primary_zone(c))
                    continue;
                if (!has_primary && c.dist > LOCK_ON_ACQUIRE_RANGE)
                    continue;
                any_eligible = true;
                if (c.tier < best_tier)
                    best_tier = c.tier;
            }
            if (!any_eligible)
                return false;

            bool found = false;
            float best_score = 1e30f;
            for (const Lock_On_Candidate &c : candidates)
            {
                if (has_primary && !is_in_primary_zone(c))
                    continue;
                if (!has_primary && c.dist > LOCK_ON_ACQUIRE_RANGE)
                    continue;
                if (c.tier != best_tier)
                    continue;

                const float center_pen = c.on_screen ? (std::fabs(c.sx_norm - 0.5f) * 90.0f) : 140.0f;
                const float score = c.dist + center_pen;
                if (!found || score < best_score)
                {
                    best_score = score;
                    best_out = c;
                    found = true;
                }
            }
            return found;
        }

        bool calibrate_camera_yaw_locked(const uint8_t *rdram, uint32_t cam_addr, Lock_On_State &ls)
        {
            const float eye_x = read_f32(rdram, cam_addr + CAM_OFF_EYE_POS + 0u);
            const float eye_z = read_f32(rdram, cam_addr + CAM_OFF_EYE_POS + 8u);
            const float lx = read_f32(rdram, cam_addr + CAM_OFF_LOOK_AT + 0u);
            const float lz = read_f32(rdram, cam_addr + CAM_OFF_LOOK_AT + 8u);
            const float fx = lx - eye_x;
            const float fz = lz - eye_z;
            if ((fx * fx + fz * fz) < 0.25f)
                return ls.yaw_calibrated;

            const float cur_yaw = read_f32(rdram, cam_addr + CAM_OFF_ROT_Y);
            if (!std::isfinite(cur_yaw))
                return ls.yaw_calibrated;

            const float base_ang = std::atan2(fx, fz);
            struct Conv
            {
                float sign;
                float offset;
            };
            static constexpr Conv CONVS[4] = {
                {1.0f, 0.0f},
                {1.0f, PI_F},
                {-1.0f, 0.0f},
                {-1.0f, PI_F}};

            float best_err = 1e9f;
            Conv best_conv{1.0f, 0.0f};
            for (const Conv &cv : CONVS)
            {
                const float pred = wrap_angle_pi(cv.sign * base_ang + cv.offset);
                const float err = std::fabs(wrap_angle_pi(cur_yaw - pred));
                if (err < best_err)
                {
                    best_err = err;
                    best_conv = cv;
                }
            }

            if (best_err < 0.35f)
            {
                ls.yaw_calibrated = true;
                ls.yaw_sign = best_conv.sign;
                ls.yaw_offset = best_conv.offset;
            }
            return ls.yaw_calibrated;
        }

        float compute_desired_yaw(const Lock_On_State &ls, float dx, float dz)
        {
            const float base_ang = std::atan2(dx, dz);
            const float sign = ls.yaw_calibrated ? ls.yaw_sign : 1.0f;
            const float offset = ls.yaw_calibrated ? ls.yaw_offset : 0.0f;
            return wrap_angle_pi(sign * base_ang + offset);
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
            st.pending_timer_override = false;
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

            if (found.empty())
            {
                std::error_code ec;
                const std::filesystem::path fallbacks[2] = {
                    std::filesystem::path("game") / "LINKDATA" / "LINKDATA.AFS",
                    std::filesystem::path("LINKDATA") / "LINKDATA.AFS"};
                for (const std::filesystem::path &cand : fallbacks)
                {
                    if (std::filesystem::exists(cand, ec))
                    {
                        found = cand;
                        break;
                    }
                }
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

        // Decodes raw Sony PS2 SPU2 4-bit ADPCM blocks into mono 16-bit PCM.
        void decode_ps2_adpcm(const uint8_t *data, size_t size_bytes, std::vector<int16_t> &out_pcm)
        {
            static constexpr int32_t COEF_0[5] = {0, 60, 115, 98, 122};
            static constexpr int32_t COEF_1[5] = {0, 0, -52, -55, -60};

            out_pcm.clear();
            if (!data || size_bytes < 16u)
                return;

            const size_t block_count = size_bytes / 16u;
            out_pcm.reserve(block_count * 28u);

            int32_t s1 = 0;
            int32_t s2 = 0;
            for (size_t b = 0u; b < block_count; ++b)
            {
                const uint8_t *blk = data + b * 16u;
                uint8_t shift = blk[0] & 0x0Fu;
                if (shift > 12u)
                    shift = 9u;
                uint8_t filt = (blk[0] >> 4u) & 0x07u;
                if (filt > 4u)
                    filt = 0u;
                const uint8_t flags = blk[1];

                for (int i = 0; i < 28; ++i)
                {
                    const uint8_t packed = blk[2 + (i >> 1)];
                    const uint8_t nib = (i & 1) ? static_cast<uint8_t>(packed >> 4u) : static_cast<uint8_t>(packed & 0x0Fu);
                    const int32_t signed_nib = (nib >= 8u) ? (static_cast<int32_t>(nib) - 16) : static_cast<int32_t>(nib);
                    const int32_t raw = signed_nib << (12u - shift);
                    const int32_t filtered = raw + ((COEF_0[filt] * s1 + COEF_1[filt] * s2 + 32) >> 6);
                    const int32_t clamped = std::clamp(filtered, -32768, 32767);
                    s2 = s1;
                    s1 = clamped;
                    out_pcm.push_back(static_cast<int16_t>(clamped));
                }

                if (flags == 1u || flags == 7u)
                    break;
            }
        }

        // Linearly resamples mono PCM from src_rate to HOST_AUDIO_SAMPLE_RATE (48 kHz).
        std::vector<int16_t> resample_mono_to_48k(const std::vector<int16_t> &src, uint32_t src_rate)
        {
            if (src.empty() || src_rate == 0u)
                return {};
            if (src_rate == HOST_AUDIO_SAMPLE_RATE)
                return src;

            const double ratio = static_cast<double>(src_rate) / static_cast<double>(HOST_AUDIO_SAMPLE_RATE);
            const size_t out_len = static_cast<size_t>(
                (static_cast<uint64_t>(src.size()) * HOST_AUDIO_SAMPLE_RATE) / src_rate);
            if (out_len == 0u)
                return {};

            std::vector<int16_t> dst(out_len);
            const size_t last_idx = src.size() - 1u;
            for (size_t i = 0u; i < out_len; ++i)
            {
                const double pos = static_cast<double>(i) * ratio;
                const size_t idx0 = static_cast<size_t>(pos);
                const size_t idx1 = (idx0 < last_idx) ? (idx0 + 1u) : last_idx;
                const double frac = pos - static_cast<double>(idx0);
                const double val = static_cast<double>(src[idx0]) * (1.0 - frac) +
                                   static_cast<double>(src[idx1]) * frac;
                dst[i] = static_cast<int16_t>(std::clamp(static_cast<int32_t>(val), -32768, 32767));
            }
            return dst;
        }

        // Scans stage Head sound banks (FID 2081..2439) inside the user's LINKDATA.AFS once per session
        // to index each fighter's authentic NPC boss charge-up cry (Head Prog 22, se_id = 239 + pl_id)
        // and boss defeat/death voice (Head Prog 21, se_id = 200 + pl_id).
        void build_boss_voice_index_locked(const std::filesystem::path &afs_path)
        {
            if (g_voice_index_built)
                return;
            g_voice_index_built = true;
            g_boss_charge_voice_index = {};
            g_boss_death_voice_index = {};

            std::vector<uint8_t> hd;
            for (uint32_t hd_fid = STAGE_HEAD_FID_MIN; hd_fid <= STAGE_HEAD_FID_MAX; hd_fid += 2u)
            {
                uint64_t hd_off = 0u;
                uint32_t hd_sz = 0u;
                if (!ps2x::io_cache::getAfsSubfileRange(afs_path, hd_fid, hd_off, hd_sz))
                    continue;
                if (hd_sz < 0x40u || hd_sz > 0x10000u)
                    continue;

                uint64_t bd_off = 0u;
                uint32_t bd_sz = 0u;
                if (!ps2x::io_cache::getAfsSubfileRange(afs_path, hd_fid - 1u, bd_off, bd_sz) || bd_sz < BOSS_VOICE_MIN_BYTES)
                    continue;

                hd.resize(hd_sz);
                if (!ps2x::io_cache::readHostRangeCached(afs_path, hd_off, hd.data(), hd_sz))
                    continue;
                if (read_le32(hd.data()) != MAGIC_HEAD)
                    continue;

                const uint32_t prog_off = read_le32(hd.data() + 0x14u);
                const uint32_t smpl_off = read_le32(hd.data() + 0x18u);
                const uint32_t vagi_off = read_le32(hd.data() + 0x1Cu);
                if (prog_off + 12u > hd_sz || smpl_off + 16u > hd_sz || vagi_off + 16u > hd_sz)
                    continue;

                if (read_le32(hd.data() + prog_off) != MAGIC_PROG ||
                    read_le32(hd.data() + smpl_off) != MAGIC_SMPL ||
                    read_le32(hd.data() + vagi_off) != MAGIC_VAGI)
                {
                    continue;
                }

                const uint32_t prog_max = read_le32(hd.data() + prog_off + 8u);
                const uint32_t smpl_max = read_le32(hd.data() + smpl_off + 8u);
                const uint32_t vagi_max = read_le32(hd.data() + vagi_off + 8u);

                for (const uint32_t prog : {BOSS_VOICE_PROG_CHARGE, BOSS_VOICE_PROG_DEATH})
                {
                    if (prog > prog_max || prog_off + 12u + (prog + 1u) * 4u > hd_sz)
                        continue;

                    const uint32_t rel = read_le32(hd.data() + prog_off + 12u + prog * 4u);
                    if (rel == 0xFFFFFFFFu || prog_off + rel + 8u > hd_sz)
                        continue;

                    auto &dst_table = (prog == BOSS_VOICE_PROG_CHARGE)
                                          ? g_boss_charge_voice_index
                                          : g_boss_death_voice_index;

                    const uint32_t po = prog_off + rel;
                    const uint8_t n_splits = hd[po];
                    for (uint32_t k = 0u; k < n_splits; ++k)
                    {
                        const uint32_t sp_off = po + 8u + k * 14u;
                        if (sp_off + 14u > hd_sz)
                            break;

                        const uint8_t low_key = hd[sp_off + 2u];
                        const uint8_t high_key = hd[sp_off + 3u];
                        const uint16_t smpl_idx = read_le16(hd.data() + sp_off + 12u);
                        if (smpl_idx > smpl_max)
                            continue;

                        const uint32_t smpl_ent = smpl_off + 16u + static_cast<uint32_t>(smpl_idx) * 12u;
                        if (smpl_ent + 12u > hd_sz)
                            continue;

                        const uint16_t vag_idx = read_le16(hd.data() + smpl_ent + 10u);
                        if (vag_idx > vagi_max)
                            continue;

                        const uint32_t vagi_ent = vagi_off + 16u + static_cast<uint32_t>(vag_idx) * 16u;
                        if (vagi_ent + 16u > hd_sz)
                            continue;

                        const uint32_t vag_off = read_le32(hd.data() + vagi_ent + 0u);
                        const uint32_t vag_sz = read_le32(hd.data() + vagi_ent + 4u);
                        const uint32_t vag_rate = read_le32(hd.data() + vagi_ent + 12u);
                        if (vag_sz < BOSS_VOICE_MIN_BYTES || vag_off + vag_sz > bd_sz ||
                            vag_rate < 4000u || vag_rate > HOST_AUDIO_SAMPLE_RATE)
                        {
                            continue;
                        }

                        for (uint32_t key = low_key; key <= high_key; ++key)
                        {
                            if (key < BOSS_VOICE_KEY_BASE || key >= BOSS_VOICE_KEY_BASE + 32u)
                                continue;
                            const uint32_t pid = key - BOSS_VOICE_KEY_BASE;
                            const Boss_Voice_Locator &cur = dst_table[pid];

                            const bool better = !cur.valid ||
                                                (vag_rate > cur.vag_rate) ||
                                                (vag_rate == cur.vag_rate && vag_sz > cur.vag_sz);
                            if (better)
                            {
                                dst_table[pid] = Boss_Voice_Locator{
                                    hd_fid - 1u, vag_off, vag_sz, vag_rate, static_cast<uint8_t>(prog), true};
                            }
                        }
                    }
                }
            }

            uint32_t charge_count = 0u;
            uint32_t death_count = 0u;
            for (uint32_t i = 0u; i < 32u; ++i)
            {
                if (g_boss_charge_voice_index[i].valid)
                    ++charge_count;
                if (g_boss_death_voice_index[i].valid)
                    ++death_count;
            }
            std::cerr << "[basara_boss_mod] indexed " << charge_count << " charge (Prog 22) + "
                      << death_count << " death (Prog 21) voices from "
                      << afs_path.filename().string() << std::endl;
        }

        std::shared_ptr<const std::vector<int16_t>> ensure_host_voice_pcm_48k(uint32_t raw_pl_id,
                                                                              bool is_death_voice)
        {
            if (raw_pl_id >= 32u)
                return nullptr;

            // Resolve LINKDATA.AFS before locking g_voice_cache_mutex to keep lock ordering clean.
            {
                std::lock_guard<std::mutex> lock(g_voice_cache_mutex);
                auto &cache = is_death_voice ? g_boss_death_pcm_cache : g_boss_charge_pcm_cache;
                auto it = cache.find(raw_pl_id);
                if (it != cache.end())
                    return it->second;
            }

            const std::filesystem::path afs_path = resolve_linkdata_afs_path();
            if (afs_path.empty())
                return nullptr;

            Boss_Voice_Locator loc{};
            {
                std::lock_guard<std::mutex> lock(g_voice_cache_mutex);
                auto &cache = is_death_voice ? g_boss_death_pcm_cache : g_boss_charge_pcm_cache;
                auto it = cache.find(raw_pl_id);
                if (it != cache.end())
                    return it->second;

                if (!g_voice_index_built)
                    build_boss_voice_index_locked(afs_path);

                const auto &index = is_death_voice ? g_boss_death_voice_index : g_boss_charge_voice_index;
                loc = index[raw_pl_id];
                if (!loc.valid)
                {
                    cache[raw_pl_id] = nullptr;
                    return nullptr;
                }
            }

            uint64_t bd_afs_off = 0u;
            uint32_t bd_afs_sz = 0u;
            if (!ps2x::io_cache::getAfsSubfileRange(afs_path, loc.bd_fid, bd_afs_off, bd_afs_sz) ||
                loc.vag_off + loc.vag_sz > bd_afs_sz)
            {
                return nullptr;
            }

            std::vector<uint8_t> adpcm(loc.vag_sz);
            if (!ps2x::io_cache::readHostRangeCached(afs_path, bd_afs_off + loc.vag_off, adpcm.data(), loc.vag_sz))
                return nullptr;

            std::vector<int16_t> raw_pcm;
            decode_ps2_adpcm(adpcm.data(), adpcm.size(), raw_pcm);
            std::vector<int16_t> pcm_48k = resample_mono_to_48k(raw_pcm, loc.vag_rate);
            if (pcm_48k.empty())
                return nullptr;

            auto shared_pcm = std::make_shared<const std::vector<int16_t>>(std::move(pcm_48k));
            {
                std::lock_guard<std::mutex> lock(g_voice_cache_mutex);
                auto &cache = is_death_voice ? g_boss_death_pcm_cache : g_boss_charge_pcm_cache;
                cache[raw_pl_id] = shared_pcm;
            }
            if (!is_death_voice)
                g_boss_voices_loaded_count.fetch_add(1u, std::memory_order_relaxed);
            std::cerr << "[basara_boss_mod] loaded " << (is_death_voice ? "death" : "charge")
                      << " voice pl_id=" << raw_pl_id
                      << " (prog=" << static_cast<unsigned>(loc.prog)
                      << ", " << loc.vag_rate << "Hz -> " << HOST_AUDIO_SAMPLE_RATE
                      << "Hz, " << shared_pcm->size() << " samples)" << std::endl;
            return shared_pcm;
        }

        bool play_host_voice(uint32_t pl_addr, uint32_t raw_pl_id, bool is_death_voice)
        {
            auto pcm = ensure_host_voice_pcm_48k(raw_pl_id, is_death_voice);
            if (!pcm || pcm->empty())
                return false;

            std::lock_guard<std::mutex> lock(g_voice_play_mutex);
            const uint32_t key_pl = pl_addr & PS2_RAM_MASK;
            for (Active_Host_Voice &av : g_active_host_voices)
            {
                if (av.pl_addr == key_pl)
                {
                    av.pcm_48k = std::move(pcm);
                    av.cursor = 0u;
                    g_active_host_voice_count.store(
                        static_cast<uint32_t>(g_active_host_voices.size()), std::memory_order_release);
                    return true;
                }
            }
            if (g_active_host_voices.size() >= 4u)
                g_active_host_voices.erase(g_active_host_voices.begin());

            g_active_host_voices.push_back(Active_Host_Voice{key_pl, std::move(pcm), 0u});
            g_active_host_voice_count.store(
                static_cast<uint32_t>(g_active_host_voices.size()), std::memory_order_release);
            return true;
        }

        bool play_host_boss_voice(uint32_t pl_addr, uint32_t raw_pl_id)
        {
            return play_host_voice(pl_addr, raw_pl_id, false);
        }

        bool play_host_death_voice(uint32_t pl_addr, uint32_t raw_pl_id)
        {
            return play_host_voice(pl_addr, raw_pl_id, true);
        }

        // Triggers authentic charge audio:
        // 1) Charge aura energy hum (cPl::plSeReq3D bank 7, cue 189)
        // 2) Force-loaded authentic NPC boss charge voice from LINKDATA.AFS (Prog 21 / Prog 22 ADPCM -> 48 kHz host mix)
        // 3) Optional instant SPU2 player shout from permanently loaded player bank 0
        void trigger_boss_charge_audio(uint8_t *rdram,
                                       R5900Context *ctx,
                                       PS2Runtime *runtime,
                                       uint32_t pl_addr,
                                       uint8_t pending_rno1,
                                       uint32_t shout_index)
        {
            const uint32_t raw_pl_id = read_u16(rdram, pl_addr + OFF_PL_ID);

            // 1. Always trigger the charge aura energy hum (bank 7, se 189) on charge start.
            if (g_fn_pl_se_req_3d)
            {
                call_guest_helper_ret(rdram, ctx, runtime,
                                      g_fn_pl_se_req_3d, ADDR_PL_SE_REQ_3D,
                                      pl_addr, CHARGE_AURA_HUM_BANK, CHARGE_AURA_HUM_SE, pl_addr);
            }

            const int vmode = g_voice_mode.load(std::memory_order_relaxed);

            // 2. Authentic force-loaded NPC boss charge-up voice line (works on every stage for all 30 fighters).
            if (vmode == VOICE_MODE_BOSS_CHARGE || vmode == VOICE_MODE_BOSS_AND_SHOUT)
            {
                const bool played_host_vag = play_host_boss_voice(pl_addr, raw_pl_id);
                if (!played_host_vag && g_fn_play_voice)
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
            }

            // 3. Optional instant SPU2 player action shout from permanently loaded player SE bank 0.
            if ((vmode == VOICE_MODE_BOSS_AND_SHOUT || vmode == VOICE_MODE_SHOUT_ONLY) && g_fn_pl_se_req_3d)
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
            reset_lock_on_state();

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
            reset_lock_on_state();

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
                if (is_hard_or_higher(diff))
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
        // In Hard/Extreme: steady Basara auto-recovery at HP <= 45% + doubled red-HP speed.
        // In Maximum (True Boss): mirrors Capcom's Boss NPC cPl::plEmGaugeCalc (0x001E8F30) —
        // combat hits (+0x9A8) and item pickups (+0x9AC) still build Basara Gauge during Battle Drive,
        // while passive low-HP/equipment auto-refill is frozen during Drive (filtered in spAdd + skipped below).
        // When Drive is inactive, low-HP auto-recovery starts at HP <= 50% and accelerates at Red HP.
        void hook_pl_gauge_calc_0x1e8ce0(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (!g_orig_pl_gauge_calc)
            {
                ctx->pc = GPR_U32(ctx, 31);
                return;
            }

            const uint32_t orig_ra = GPR_U32(ctx, 31);
            const uint32_t pl_addr = GPR_U32(ctx, 4);
            const bool human = is_human_player(rdram, pl_addr);

            g_orig_pl_gauge_calc(rdram, ctx, runtime);

            if (ctx->pc != orig_ra || !is_boss_mod_active() || !human)
                return;

            const int diff = active_difficulty();
            if (!is_hard_or_higher(diff))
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

            const int64_t low_hp_pct = (diff == DIFF_MAXIMUM) ? 50 : 45;
            if (cur_hp <= RED_HP_THRESHOLD)
            {
                add_basara_sp_with_drive_check(rdram, ctx, runtime, pl_addr, AUTO_SP_RED_HP_BONUS);
            }
            else if (static_cast<int64_t>(cur_hp) * 100 <= static_cast<int64_t>(max_hp) * low_hp_pct)
            {
                add_basara_sp_with_drive_check(rdram, ctx, runtime, pl_addr, AUTO_SP_LOW_HP_RATE);
            }
        }

        // Hook 9: cPl::spAdd(int) @ 0x001F9848
        // In Maximum (True Boss), blocks passive Basara auto-fill (vanilla Red-HP & equipment auto-fill)
        // during Battle Drive while allowing combat hits (+0x9A8) and item pickups (+0x9AC), matching Boss NPCs.
        // Grants +1 Battle Drive stock on the rising edge when Basara Gauge becomes full.
        void hook_sp_add_0x1f9848(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (!g_orig_sp_add)
            {
                ctx->pc = GPR_U32(ctx, 31);
                return;
            }

            const uint32_t orig_ra = GPR_U32(ctx, 31);
            const uint32_t pl_addr = GPR_U32(ctx, 4);
            const bool human = is_human_player(rdram, pl_addr);

            if (human && is_maximum_active() &&
                ((read_u32(rdram, pl_addr + OFF_STATUS_7A8) & FLAG_DRIVE_ACTIVE_7A8) != 0u) &&
                (orig_ra == RA_PL_GAUGE_RED_HP_AUTO || orig_ra == RA_PL_GAUGE_EQ_AUTO))
            {
                ctx->pc = orig_ra;
                return;
            }

            const bool track_human = g_basara_full_grants_drive.load(std::memory_order_relaxed) &&
                                     human &&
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
        // Runs right before cPl::plCk() each frame: clears hit-cancel flag for protected forms,
        // unlocks Masamune Six-Claws guarding, blocks Triangle buffering during Boss Charge-Up,
        // and in Extreme/Maximum blocks Circle (Basara Art) while triggering Charge-Up fake-out.
        void hook_sub_move_0x1dbcd8(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (!g_orig_sub_move)
            {
                ctx->pc = GPR_U32(ctx, 31);
                return;
            }

            const uint32_t orig_ra = GPR_U32(ctx, 31);
            const uint32_t pl_addr = GPR_U32(ctx, 4);
            if (is_human_player(rdram, pl_addr))
            {
                clear_hit_flag_if_protected_form(rdram, pl_addr);
                unlock_masamune_six_claws_guard(rdram, pl_addr);
            }

            g_orig_sub_move(rdram, ctx, runtime);

            if (ctx->pc != orig_ra || !is_human_player(rdram, pl_addr))
                return;

            clear_hit_flag_if_protected_form(rdram, pl_addr);
            unlock_masamune_six_claws_guard(rdram, pl_addr);

            const bool extreme_active = is_boss_mod_active() && is_extreme_or_maximum(active_difficulty());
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
        // Masamune Six-Claws guard unlock, Maximum Drive Basara clamp, and Extreme/Maximum Basara Art lockout.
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
            clear_hit_flag_if_protected_form(rdram, pl_addr);
            unlock_masamune_six_claws_guard(rdram, pl_addr);

            uint8_t cur_rno1 = read_u8(rdram, pl_addr + OFF_RNO1);
            uint8_t cur_rno2 = read_u8(rdram, pl_addr + OFF_RNO2);
            const int diff = active_difficulty();
            const bool boss_active = is_boss_mod_active();
            const bool extreme_active = boss_active && is_extreme_or_maximum(diff);
            const bool drive_active = (read_u32(rdram, pl_addr + OFF_STATUS_7A8) & FLAG_DRIVE_ACTIVE_7A8) != 0u;
            const bool in_death_anim = (cur_rno1 == ACTION_DIE_PROC || cur_rno1 == ACTION_FLY_DIE_PROC);
            const bool is_dead_state = is_player_dead(rdram, pl_addr) || in_death_anim;

            // Unwind-safe per-frame gauge reconciliation + player defeat voice edge trigger:
            // Catches Basara-to-Drive grants even if cPl::spAdd unwound to the EE scheduler (e.g. during
            // skills/SFX) or if an item/revive wrote 0x9B4 directly, and guarantees Hard/Extreme/Maximum never
            // miss Drive->Basara drain or softlock at 100% Basara with 0 Drive stocks.
            // Death voice triggers strictly when entering ACTION_DIE_PROC (45) or ACTION_FLY_DIE_PROC (46),
            // never on HP <= 0 alone (respecting Basara 2's survival/revival safeguards).
            bool need_drive_grant = false;
            bool mark_full_bar_granted = false;
            bool trigger_death_voice = false;
            {
                std::lock_guard<std::mutex> lock(g_state_mutex);
                Player_Mod_State &st = get_player_state_locked(pl_addr);

                if (in_death_anim)
                {
                    if (!st.prev_in_death_anim && boss_active)
                        trigger_death_voice = true;
                    st.prev_in_death_anim = true;
                }
                else
                {
                    st.prev_in_death_anim = false;
                }

                if (is_dead_state)
                {
                    st.drive_granted_for_full_bar = false;
                    st.drive_basara_drained_this_activation = false;
                    st.prev_drive_active = false;
                    st.prev_basara_ext_cur = 0;
                }
                else if (cur_rno1 != ACTION_EVENT)
                {
                    if (boss_active && is_hard_or_higher(diff))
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
                                else if (boss_active && is_hard_or_higher(diff) &&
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

            if (trigger_death_voice)
            {
                const int vmode = g_voice_mode.load(std::memory_order_relaxed);
                if (vmode == VOICE_MODE_BOSS_CHARGE || vmode == VOICE_MODE_BOSS_AND_SHOUT)
                    (void)play_host_death_voice(pl_addr, read_u16(rdram, pl_addr + OFF_PL_ID));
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
                    // Extreme (True Boss NPC): strictly prohibit Basara Art and turn Circle presses into a
                    // Boss Charge-Up fake-out (pose, aura, and boss voice, then straight back to idle).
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
                                cur_rno1 != ACTION_BASARA_DAMA)
                            {
                                st.is_custom_charging = true;
                                st.charge_initialized = false;
                                st.pending_action_rno1 = 0u;
                                st.pending_ryuha_slot = 0u;

                                call_guest_helper_ret(rdram, ctx, runtime, g_fn_del_atk_effect, ADDR_DEL_ATK_EFFECT, pl_addr);
                                write_u32(rdram, pl_addr + OFF_PAD_BUF_8A4, 0u);
                                write_u32(rdram, pl_addr + OFF_PAD_BUF_8A8, 0u);
                                write_u32(rdram, pl_addr + OFF_PAD_BUF_8AC, 0u);
                                suppress_skill_input_during_charge(rdram, pl_addr);
                                suppress_basara_art_inputs(rdram, pl_addr);
                                write_u8(rdram, pl_addr + OFF_RNO1, ACTION_TAME);
                                write_u8(rdram, pl_addr + OFF_RNO2, 0u);
                                cur_rno1 = ACTION_TAME;
                                cur_rno2 = 0u;
                                g_boss_charges_count.fetch_add(1u, std::memory_order_relaxed);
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
            bool pending_timer_override = false;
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
                    pending_timer_override = it->second.pending_timer_override;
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
            if (is_boss_mod_active() && is_extreme_or_maximum(active_difficulty()))
                suppress_basara_art_inputs(rdram, pl_addr);

            // Prevent re-initializing an already-running charge if anything reset rno2 to 0.
            if (already_initialized && read_u8(rdram, pl_addr + OFF_RNO2) == 0u)
                write_u8(rdram, pl_addr + OFF_RNO2, 1u);

            // Catch-up charge timer override if the init frame unwound before updating OFF_TAME_TIMER.
            if (pending_timer_override && read_u8(rdram, pl_addr + OFF_RNO2) != 0u)
            {
                const int dur = std::clamp(g_charge_duration_frames.load(std::memory_order_relaxed), 6, 120);
                write_u16(rdram, pl_addr + OFF_TAME_TIMER, static_cast<uint16_t>(dur));
                pending_timer_override = false;
                std::lock_guard<std::mutex> lock(g_state_mutex);
                auto it = g_player_states.find(pl_addr & PS2_RAM_MASK);
                if (it != g_player_states.end())
                    it->second.pending_timer_override = false;
            }

            const bool is_init_frame = (!already_initialized && read_u8(rdram, pl_addr + OFF_RNO2) == 0u);
            uint32_t orig_mot_pack = 0u;
            uint32_t orig_seq_pack = 0u;
            bool swapped_packs = false;

            if (is_init_frame)
            {
                // Run charge voice/SFX and mark initialized BEFORE calling g_orig_r1_tame, because
                // r1_Tame sets rno2 = 1 and can unwind to the EE scheduler during frame-1 effect spawns.
                trigger_boss_charge_audio(rdram, ctx, runtime, pl_addr, pending_rno1, shout_idx);

                {
                    std::lock_guard<std::mutex> lock(g_state_mutex);
                    auto it = g_player_states.find(pl_addr & PS2_RAM_MASK);
                    if (it != g_player_states.end())
                    {
                        it->second.charge_initialized = true;
                        it->second.pending_timer_override = true;
                        ++it->second.shout_toggle;
                    }
                }
                pending_timer_override = true;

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

            // Override vanilla 120-frame charge duration even if r1_Tame unwound after setting rno2 = 1.
            if (pending_timer_override && read_u8(rdram, pl_addr + OFF_RNO2) != 0u)
            {
                const int dur = std::clamp(g_charge_duration_frames.load(std::memory_order_relaxed), 6, 120);
                write_u16(rdram, pl_addr + OFF_TAME_TIMER, static_cast<uint16_t>(dur));
                std::lock_guard<std::mutex> lock(g_state_mutex);
                auto it = g_player_states.find(pl_addr & PS2_RAM_MASK);
                if (it != g_player_states.end())
                    it->second.pending_timer_override = false;
            }

            if (g_hyper_armor_enabled.load(std::memory_order_relaxed))
                write_u16(rdram, pl_addr + OFF_POISE_TIMER, 20u);

            if (ctx->pc != orig_ra)
                return;

            // When r1_Tame finishes its countdown it writes rno1 = 0; hand off to queued skill/Basara
            // (or cleanly return to idle if this was an Extreme Circle fake-out charge with pending_rno1 == 0).
            const uint8_t after_rno1 = read_u8(rdram, pl_addr + OFF_RNO1);
            if (after_rno1 == ACTION_WAIT)
            {
                const bool extreme_block = is_boss_mod_active() &&
                                           is_extreme_or_maximum(active_difficulty()) &&
                                           (pending_rno1 == ACTION_SP_COMBO);

                std::lock_guard<std::mutex> lock(g_state_mutex);
                Player_Mod_State &st = get_player_state_locked(pl_addr);
                clear_custom_charge_locked(st);

                if (pending_rno1 != 0u && !extreme_block)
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

            // ckSuperArmor writes -1 to cPl + 0x6D0 on super-armor hits; clear it for protected forms.
            if (ctx->pc == orig_ra)
                clear_hit_flag_if_protected_form(rdram, pl_addr);
        }

        // Hook 14: cPl::Dm_ck() @ 0x001F6258
        // Clears cPl + 0x6D0 right after taking a hit when the player is in a protected Boss-parity form/buff.
        void hook_dm_ck_0x1f6258(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (!g_orig_dm_ck)
            {
                ctx->pc = GPR_U32(ctx, 31);
                return;
            }

            const uint32_t orig_ra = GPR_U32(ctx, 31);
            const uint32_t pl_addr = GPR_U32(ctx, 4);

            g_orig_dm_ck(rdram, ctx, runtime);

            if (ctx->pc == orig_ra)
                clear_hit_flag_if_protected_form(rdram, pl_addr);
        }

        // Hook 15: cPl::plResurrect_sub(int) @ 0x001FBD28
        // In Maximum difficulty, disables Battle Drive's 0-HP survival safeguard so players can die during Drive.
        // Equippable Revive items (cPl::plRevive @ 0x001FBC50) and non-Drive safeguards remain untouched.
        void hook_pl_resurrect_sub_0x1fbd28(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t orig_ra = GPR_U32(ctx, 31);
            const uint32_t pl_addr = GPR_U32(ctx, 4);

            if (is_maximum_active() &&
                is_human_player(rdram, pl_addr) &&
                ((read_u32(rdram, pl_addr + OFF_STATUS_7A8) & FLAG_DRIVE_ACTIVE_7A8) != 0u) &&
                (orig_ra == RA_DM_CK_DRIVE_RESURRECT || orig_ra == RA_DM_CK_ONESHOT_RESURRECT))
            {
                ctx->pc = orig_ra;
                return;
            }

            if (g_orig_pl_resurrect_sub)
                g_orig_pl_resurrect_sub(rdram, ctx, runtime);
            else
                ctx->pc = orig_ra;
        }

        // Hook 16: cPl::DmgCalc() @ 0x001F7650
        // In Maximum difficulty, removes the human-only 0.25x Battle Drive incoming damage multiplier
        // (matching Boss NPC incoming damage taken) by temporarily hiding FLAG_DRIVE_ACTIVE_7A8 during DmgCalc.
        void hook_dmg_calc_0x1f7650(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (!g_orig_dmg_calc)
            {
                ctx->pc = GPR_U32(ctx, 31);
                return;
            }

            const uint32_t pl_addr = GPR_U32(ctx, 4);
            const bool strip_drive_dr = is_maximum_active() &&
                                        is_human_player(rdram, pl_addr) &&
                                        ((read_u32(rdram, pl_addr + OFF_STATUS_7A8) & FLAG_DRIVE_ACTIVE_7A8) != 0u);

            struct Scoped_Drive_Flag_Restore
            {
                uint8_t *mem = nullptr;
                uint32_t addr = 0u;
                bool active = false;
                ~Scoped_Drive_Flag_Restore()
                {
                    if (active && mem)
                    {
                        const uint32_t cur = read_u32(mem, addr + OFF_STATUS_7A8);
                        write_u32(mem, addr + OFF_STATUS_7A8, cur | FLAG_DRIVE_ACTIVE_7A8);
                    }
                }
            } guard{rdram, pl_addr, strip_drive_dr};

            if (strip_drive_dr)
            {
                const uint32_t cur = read_u32(rdram, pl_addr + OFF_STATUS_7A8);
                write_u32(rdram, pl_addr + OFF_STATUS_7A8, cur & ~FLAG_DRIVE_ACTIVE_7A8);
            }

            g_orig_dmg_calc(rdram, ctx, runtime);
        }

        // Hook 17: cPl::AddDmgToGauge(int) @ 0x001F7B30
        // Passes through so taking hits still builds Basara Gauge during Battle Drive in Maximum (True Boss),
        // matching Capcom's Boss NPC gauge behavior (cPl::plEmGaugeCalc @ 0x001E8F30).
        void hook_add_dmg_to_gauge_0x1f7b30(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (g_orig_add_dmg_to_gauge)
                g_orig_add_dmg_to_gauge(rdram, ctx, runtime);
            else
                ctx->pc = GPR_U32(ctx, 31);
        }

        // Hook 18: cPl::setPlPadData() @ 0x001EA9A0
        // Suppresses D-Pad Left/Right movement bits ONLY while locked on (leaving Left Stick & menus untouched),
        // suppresses native R2 player bit while locked on, and gently aligns player rotY (+0x14) on attacks.
        // R2 toggling, D-Pad cycling, and Right Stick break-out run in hook_camera_update_0x10bef0 so they
        // never drop inputs during hitstop, combos, or skill animations.
        void hook_set_pl_pad_data_0x1ea9a0(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (!g_orig_set_pl_pad_data)
            {
                ctx->pc = GPR_U32(ctx, 31);
                return;
            }

            const uint32_t orig_ra = GPR_U32(ctx, 31);
            const uint32_t pl_addr = GPR_U32(ctx, 4);

            g_orig_set_pl_pad_data(rdram, ctx, runtime);

            if (ctx->pc != orig_ra || !is_human_player(rdram, pl_addr))
                return;

            const uint8_t pad_no = read_u8(rdram, pl_addr + OFF_PAD_NO);
            if (pad_no != 0u || !g_lock_on_enabled.load(std::memory_order_relaxed))
                return;

            Lock_On_State snap{};
            {
                std::lock_guard<std::mutex> lock(g_lock_on_mutex);
                snap = g_lock_on;
            }
            if (!snap.active)
                return;

            uint32_t pad_held = read_u32(rdram, pl_addr + OFF_PAD_HELD);
            uint32_t pad_trig = read_u32(rdram, pl_addr + OFF_PAD_TRIG);
            const uint16_t raw_held = read_u16(rdram, ADDR_RAW_PAD_P1 + 0u);
            bool pad_modified = false;

            // Keep native R2 camera bit suppressed while locked on (L1 = 0x0004 is never touched).
            if ((raw_held & RAW_PAD_R2_BIT) != 0u &&
                ((pad_held & PAD_MASK_R2_CAM) != 0u || (pad_trig & PAD_MASK_R2_CAM) != 0u))
            {
                pad_held &= ~PAD_MASK_R2_CAM;
                pad_trig &= ~PAD_MASK_R2_CAM;
                pad_modified = true;
            }

            // Suppress D-Pad Left/Right movement bits ONLY when Left Stick is not actively pushing that direction.
            const uint32_t joy_ptr = read_u32(rdram, pl_addr + OFF_JOY_WORK_PTR);
            const int8_t joy_lx = is_valid_guest_ptr(joy_ptr, 0x50u) ? read_s8(rdram, joy_ptr + OFF_JOY_LX) : 0;
            if ((raw_held & RAW_PAD_DPAD_LEFT) != 0u && joy_lx >= -100)
            {
                pad_held &= ~PAD_MASK_DPAD_LEFT;
                pad_trig &= ~PAD_MASK_DPAD_LEFT;
                pad_modified = true;
            }
            if ((raw_held & RAW_PAD_DPAD_RIGHT) != 0u && joy_lx <= 100)
            {
                pad_held &= ~PAD_MASK_DPAD_RIGHT;
                pad_trig &= ~PAD_MASK_DPAD_RIGHT;
                pad_modified = true;
            }
            if (pad_modified)
            {
                write_u32(rdram, pl_addr + OFF_PAD_HELD, pad_held);
                write_u32(rdram, pl_addr + OFF_PAD_TRIG, pad_trig);
            }

            // Gently align true player yaw (cPl + 0x14, NEVER +0x244 color!) toward locked target on attacks.
            float dist_chk = 0.0f;
            if ((pad_trig & PAD_MASK_ATTACK_TRIG) != 0u &&
                snap.yaw_calibrated &&
                !is_player_dead(rdram, pl_addr) &&
                read_u8(rdram, pl_addr + OFF_RNO1) != ACTION_EVENT &&
                is_valid_lock_target(rdram, pl_addr, snap.target_enemy, LOCK_ON_LEASH_RANGE, dist_chk))
            {
                const float dx = read_f32(rdram, snap.target_enemy + OFF_POS_X) - read_f32(rdram, pl_addr + OFF_POS_X);
                const float dz = read_f32(rdram, snap.target_enemy + OFF_POS_Z) - read_f32(rdram, pl_addr + OFF_POS_Z);
                if ((dx * dx + dz * dz) > 0.25f)
                    write_f32(rdram, pl_addr + OFF_ROT_Y, compute_desired_yaw(snap, dx, dz));
            }
        }

        // Hook 19: cCamera normal move @ 0x0010AC90
        // Prevents native R2 camera-recenter (cam + 0x6EC -> cam + 0xC98) and pre-seeds smooth_yaw
        // so NormalMove does not tug-of-war against Lock-On steering.
        void hook_camera_normal_move_0x10ac90(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t cam_addr = GPR_U32(ctx, 4);
            if (g_lock_on_enabled.load(std::memory_order_relaxed) &&
                is_valid_guest_ptr(cam_addr, 0xD00u) &&
                (cam_addr & PS2_RAM_MASK) == (get_active_camera_addr(rdram) & PS2_RAM_MASK))
            {
                Lock_On_State snap{};
                {
                    std::lock_guard<std::mutex> lock(g_lock_on_mutex);
                    snap = g_lock_on;
                }

                bool cancel_recenter = snap.active;
                if (!cancel_recenter &&
                    read_u32(rdram, cam_addr + CAM_OFF_RECENTER_REQ) == 1u &&
                    (read_u16(rdram, ADDR_RAW_PAD_P1 + 4u) & RAW_PAD_R2_BIT) != 0u)
                {
                    const uint32_t owner_pl = read_u32(rdram, cam_addr + CAM_OFF_OWNER_PL);
                    if (is_human_player(rdram, owner_pl) && !is_player_dead(rdram, owner_pl))
                    {
                        std::vector<Lock_On_Candidate> cands;
                        collect_lock_candidates(rdram, owner_pl, cam_addr, LOCK_ON_BOSS_ONSCREEN_RANGE, cands);
                        Lock_On_Candidate dummy{};
                        cancel_recenter = pick_priority_lock_target(cands, dummy);
                    }
                }

                if (cancel_recenter)
                {
                    write_u32(rdram, cam_addr + CAM_OFF_RECENTER_REQ, 0u);
                    write_u32(rdram, cam_addr + CAM_OFF_RECENTER_TWEEN, 0u);
                }

                if (snap.active && snap.smooth_yaw_init && std::isfinite(snap.smooth_yaw))
                    write_f32(rdram, cam_addr + CAM_OFF_ROT_Y, snap.smooth_yaw);
            }

            if (g_orig_camera_normal_move)
                g_orig_camera_normal_move(rdram, ctx, runtime);
            else
                ctx->pc = GPR_U32(ctx, 31);
        }

        // Hook 20: cCamera::Set_ViewPosition() @ 0x0010BFF8
        // Advances our dedicated smooth_yaw toward the locked enemy and writes cam + 0xB14 cleanly
        // (eliminating all auto-follow tug-of-war stagger), right before 0x0010CBAC computes camera eye pos.
        void hook_camera_set_view_pos_0x10bff8(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t cam_addr = GPR_U32(ctx, 4);
            if (g_lock_on_enabled.load(std::memory_order_relaxed) &&
                is_valid_guest_ptr(cam_addr, 0xD00u) &&
                (cam_addr & PS2_RAM_MASK) == (get_active_camera_addr(rdram) & PS2_RAM_MASK) &&
                read_u32(rdram, cam_addr + CAM_OFF_MODE_C5C) == 0u)
            {
                Lock_On_State snap{};
                {
                    std::lock_guard<std::mutex> lock(g_lock_on_mutex);
                    if (!g_lock_on.yaw_calibrated)
                        calibrate_camera_yaw_locked(rdram, cam_addr, g_lock_on);
                    snap = g_lock_on;
                }

                float dist = 0.0f;
                if (snap.active &&
                    snap.yaw_calibrated &&
                    is_human_player(rdram, snap.owner_pl) &&
                    is_valid_lock_target(rdram, snap.owner_pl, snap.target_enemy, LOCK_ON_LEASH_RANGE, dist))
                {
                    const float px = read_f32(rdram, snap.owner_pl + OFF_POS_X);
                    const float pz = read_f32(rdram, snap.owner_pl + OFF_POS_Z);
                    const float ex = read_f32(rdram, snap.target_enemy + OFF_POS_X);
                    const float ez = read_f32(rdram, snap.target_enemy + OFF_POS_Z);
                    const float dx = ex - px;
                    const float dz = ez - pz;

                    float base_yaw = snap.smooth_yaw_init
                                         ? snap.smooth_yaw
                                         : read_f32(rdram, cam_addr + CAM_OFF_ROT_Y);
                    if (!std::isfinite(base_yaw))
                        base_yaw = 0.0f;

                    float next_yaw = base_yaw;
                    const bool should_step = (!snap.smooth_yaw_init) || (snap.last_steer_frame != snap.frame_counter);
                    if (should_step && (dx * dx + dz * dz) > 0.25f)
                    {
                        const float desired_yaw = compute_desired_yaw(snap, dx, dz);
                        if (std::isfinite(desired_yaw))
                        {
                            const float diff = wrap_angle_pi(desired_yaw - base_yaw);
                            if (std::fabs(diff) > LOCK_ON_CAM_DEADZONE)
                            {
                                const float step = std::clamp(diff * LOCK_ON_CAM_LERP,
                                                              -LOCK_ON_CAM_MAX_STEP,
                                                              LOCK_ON_CAM_MAX_STEP);
                                next_yaw = wrap_angle_pi(base_yaw + step);
                            }
                        }
                    }

                    write_f32(rdram, cam_addr + CAM_OFF_ROT_Y, next_yaw);
                    if (should_step)
                    {
                        std::lock_guard<std::mutex> lock(g_lock_on_mutex);
                        if (g_lock_on.active)
                        {
                            g_lock_on.smooth_yaw = next_yaw;
                            g_lock_on.smooth_yaw_init = true;
                            g_lock_on.last_steer_frame = g_lock_on.frame_counter;
                        }
                    }
                }
            }

            if (g_orig_camera_set_view_pos)
                g_orig_camera_set_view_pos(rdram, ctx, runtime);
            else
                ctx->pc = GPR_U32(ctx, 31);
        }

        // Hook 21: cCamera::update() @ 0x0010BEF0
        // Runs EVERY battle frame (even during hitstop/combos): handles R2 Lock-On toggle, D-Pad Left/Right
        // target cycling, Right Stick hold break-out, Boss -> Officer -> Soldier auto-reacquire,
        // accurate torso & overhead chevron 3D->2D projection, and HUD state publishing.
        void hook_camera_update_0x10bef0(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (!g_orig_camera_update)
            {
                ctx->pc = GPR_U32(ctx, 31);
                return;
            }

            const uint32_t orig_ra = GPR_U32(ctx, 31);
            const uint32_t cam_addr = GPR_U32(ctx, 4);

            g_orig_camera_update(rdram, ctx, runtime);

            if (ctx->pc != orig_ra || !is_valid_guest_ptr(cam_addr, 0xD00u))
                return;
            if ((cam_addr & PS2_RAM_MASK) != (get_active_camera_addr(rdram) & PS2_RAM_MASK))
                return;

            const uint16_t raw_held = read_u16(rdram, ADDR_RAW_PAD_P1 + 0u);
            uint16_t prev_held = 0u;
            {
                std::lock_guard<std::mutex> lock(g_lock_on_mutex);
                prev_held = g_lock_on.prev_raw_pad_held;
                g_lock_on.prev_raw_pad_held = raw_held;
            }
            const uint16_t raw_edge = static_cast<uint16_t>(raw_held & static_cast<uint16_t>(~prev_held));

            if (!g_lock_on_enabled.load(std::memory_order_relaxed))
            {
                std::lock_guard<std::mutex> lock(g_lock_on_mutex);
                if (g_lock_on.active || g_lock_on_hud.active)
                {
                    g_lock_on.active = false;
                    g_lock_on.target_enemy = 0u;
                    g_lock_on.smooth_yaw_init = false;
                    g_lock_on_hud = Lock_On_Hud_State{};
                }
                return;
            }

            const uint32_t owner_pl = read_u32(rdram, cam_addr + CAM_OFF_OWNER_PL);
            if (!is_human_player(rdram, owner_pl) ||
                is_player_dead(rdram, owner_pl) ||
                read_u8(rdram, owner_pl + OFF_RNO1) == ACTION_EVENT)
            {
                reset_lock_on_state();
                return;
            }

            Lock_On_State snap{};
            {
                std::lock_guard<std::mutex> lock(g_lock_on_mutex);
                if (!g_lock_on.yaw_calibrated)
                    calibrate_camera_yaw_locked(rdram, cam_addr, g_lock_on);
                snap = g_lock_on;
            }

            // 1. Reliable per-frame R2 toggle (never dropped by hitstop/skills).
            if ((raw_edge & RAW_PAD_R2_BIT) != 0u)
            {
                if (snap.active)
                {
                    reset_lock_on_state();
                    write_u32(rdram, cam_addr + CAM_OFF_RECENTER_REQ, 0u);
                    write_u32(rdram, cam_addr + CAM_OFF_RECENTER_TWEEN, 0u);
                    return;
                }

                std::vector<Lock_On_Candidate> cands;
                collect_lock_candidates(rdram, owner_pl, cam_addr, LOCK_ON_BOSS_ONSCREEN_RANGE, cands);
                Lock_On_Candidate best{};
                if (pick_priority_lock_target(cands, best))
                {
                    write_u32(rdram, cam_addr + CAM_OFF_RECENTER_REQ, 0u);
                    write_u32(rdram, cam_addr + CAM_OFF_RECENTER_TWEEN, 0u);

                    const float start_yaw = read_f32(rdram, cam_addr + CAM_OFF_ROT_Y);
                    std::lock_guard<std::mutex> lock(g_lock_on_mutex);
                    g_lock_on.active = true;
                    g_lock_on.owner_pl = owner_pl & PS2_RAM_MASK;
                    g_lock_on.target_enemy = best.enemy_addr;
                    g_lock_on.target_tier = best.tier;
                    g_lock_on.rstick_hold_frames = 0;
                    g_lock_on.smooth_yaw = std::isfinite(start_yaw) ? start_yaw : 0.0f;
                    g_lock_on.smooth_yaw_init = true;
                    g_lock_on.last_steer_frame = UINT64_MAX;
                    ++g_lock_on.switch_seq;
                    snap = g_lock_on;
                }
            }

            if (!snap.active)
                return;

            // 2. Right Stick continuous hold break-out (~0.23s hold breaks Lock-On smoothly).
            const uint32_t joy_ptr = read_u32(rdram, owner_pl + OFF_JOY_WORK_PTR);
            if (is_valid_guest_ptr(joy_ptr, 0x50u))
            {
                const int rx = static_cast<int>(read_s8(rdram, joy_ptr + OFF_JOY_RX));
                const int ry = static_cast<int>(read_s8(rdram, joy_ptr + OFF_JOY_RY));
                const bool rstick_pushed = (std::abs(rx) >= LOCK_ON_RSTICK_THRESHOLD) ||
                                           (std::abs(ry) >= LOCK_ON_RSTICK_THRESHOLD);
                bool break_out = false;
                {
                    std::lock_guard<std::mutex> lock(g_lock_on_mutex);
                    if (rstick_pushed)
                    {
                        ++g_lock_on.rstick_hold_frames;
                        if (g_lock_on.rstick_hold_frames >= LOCK_ON_RSTICK_BREAK_FRAMES)
                            break_out = true;
                    }
                    else
                    {
                        g_lock_on.rstick_hold_frames = 0;
                    }
                }
                if (break_out)
                {
                    reset_lock_on_state();
                    return;
                }
            }

            uint32_t target = snap.target_enemy;
            uint8_t tier = snap.target_tier;
            uint32_t sw_seq = snap.switch_seq;

            // 3. Reliable per-frame D-Pad Left / Right target cycling (monotonic camera-angle sort).
            const int cycle_dir = ((raw_edge & RAW_PAD_DPAD_RIGHT) != 0u)
                                      ? 1
                                      : (((raw_edge & RAW_PAD_DPAD_LEFT) != 0u) ? -1 : 0);
            if (cycle_dir != 0)
            {
                std::vector<Lock_On_Candidate> raw_cands;
                collect_lock_candidates(rdram, owner_pl, cam_addr, LOCK_ON_BOSS_ONSCREEN_RANGE, raw_cands);

                std::vector<Lock_On_Candidate> pool;
                pool.reserve(raw_cands.size());
                for (const Lock_On_Candidate &c : raw_cands)
                {
                    if (c.dist <= LOCK_ON_CYCLE_RANGE || (c.on_screen && c.dist <= LOCK_ON_BOSS_ONSCREEN_RANGE) ||
                        (c.enemy_addr & PS2_RAM_MASK) == (target & PS2_RAM_MASK))
                    {
                        pool.push_back(c);
                    }
                }

                if (pool.size() >= 2u)
                {
                    std::sort(pool.begin(), pool.end(),
                              [](const Lock_On_Candidate &a, const Lock_On_Candidate &b)
                              {
                                  if (a.sort_key != b.sort_key)
                                      return a.sort_key < b.sort_key;
                                  return a.enemy_addr < b.enemy_addr;
                              });

                    size_t cur_idx = pool.size();
                    for (size_t i = 0u; i < pool.size(); ++i)
                    {
                        if ((pool[i].enemy_addr & PS2_RAM_MASK) == (target & PS2_RAM_MASK))
                        {
                            cur_idx = i;
                            break;
                        }
                    }

                    size_t next_idx = 0u;
                    if (cur_idx < pool.size())
                    {
                        const int n = static_cast<int>(pool.size());
                        next_idx = static_cast<size_t>((static_cast<int>(cur_idx) + cycle_dir + n) % n);
                    }
                    else
                    {
                        next_idx = (cycle_dir > 0) ? 0u : (pool.size() - 1u);
                    }

                    target = pool[next_idx].enemy_addr;
                    tier = pool[next_idx].tier;
                    ++sw_seq;
                }
            }

            // 4. Validate target or auto-reacquire by Boss -> Officer -> Soldier priority within combat zone.
            float dist = 0.0f;
            if (!is_valid_lock_target(rdram, owner_pl, target, LOCK_ON_LEASH_RANGE, dist))
            {
                std::vector<Lock_On_Candidate> cands;
                collect_lock_candidates(rdram, owner_pl, cam_addr, LOCK_ON_BOSS_ONSCREEN_RANGE, cands);
                Lock_On_Candidate next_best{};
                if (!pick_priority_lock_target(cands, next_best))
                {
                    reset_lock_on_state();
                    return;
                }
                target = next_best.enemy_addr;
                tier = next_best.tier;
                dist = next_best.dist;
                ++sw_seq;
            }
            else
            {
                tier = classify_enemy_tier(rdram, target);
            }

            // 5. Project actual torso height (+0x6BC * 0.56) and overhead chevron (+0x6BC * 1.18) to screen space.
            const float h = get_enemy_height(rdram, target);
            const float ex = read_f32(rdram, target + OFF_POS_X);
            const float ey_feet = read_f32(rdram, target + OFF_POS_Y);
            const float ez = read_f32(rdram, target + OFF_POS_Z);

            float sx = 0.5f;
            float sy = 0.5f;
            const bool chest_front = project_world_to_screen_norm(
                rdram, cam_addr, ex, ey_feet + h * LOCK_ON_CHEST_HEIGHT_FRAC, ez, sx, sy);
            const bool on_screen = chest_front && (sx >= -0.04f && sx <= 1.04f && sy >= -0.04f && sy <= 1.04f);

            float hx = 0.5f;
            float hy = 0.5f;
            const bool head_front = project_world_to_screen_norm(
                rdram, cam_addr, ex, ey_feet + h * LOCK_ON_HEAD_HEIGHT_FRAC, ez, hx, hy);
            const bool head_on_screen = head_front && (hx >= -0.04f && hx <= 1.04f && hy >= -0.04f && hy <= 1.04f);

            const int32_t hp = read_s32(rdram, target + OFF_HP);
            const int32_t max_hp = std::max(1, read_s32(rdram, target + OFF_HP_MAX));
            const float hp_ratio = std::clamp(static_cast<float>(hp) / static_cast<float>(max_hp), 0.0f, 1.0f);
            const uint16_t boss_pl_id = get_enemy_boss_pl_id(rdram, target, tier);

            std::lock_guard<std::mutex> lock(g_lock_on_mutex);
            if (!g_lock_on.active)
                return;

            g_lock_on.owner_pl = owner_pl & PS2_RAM_MASK;
            g_lock_on.target_enemy = target;
            g_lock_on.target_tier = tier;
            g_lock_on.switch_seq = sw_seq;
            ++g_lock_on.frame_counter;

            g_lock_on_hud.active = true;
            g_lock_on_hud.on_screen = on_screen;
            g_lock_on_hud.head_on_screen = head_on_screen;
            g_lock_on_hud.screen_x_norm = sx;
            g_lock_on_hud.screen_y_norm = sy;
            g_lock_on_hud.head_x_norm = hx;
            g_lock_on_hud.head_y_norm = hy;
            g_lock_on_hud.distance = dist;
            g_lock_on_hud.hp_ratio = hp_ratio;
            g_lock_on_hud.hp_cur = std::max(0, hp);
            g_lock_on_hud.hp_max = max_hp;
            g_lock_on_hud.target_pl_id = boss_pl_id;
            g_lock_on_hud.target_tier = tier;
            g_lock_on_hud.switch_seq = sw_seq;
            g_lock_on_hud.update_frame = g_lock_on.frame_counter;
        }

        // Hook 22: cRoom::vsDemoMain() @ 0x002081F8
        // Pressing Start (P1 or P2) during the 16-second [Player] vs [Boss] preview splash immediately
        // transitions to cRoom::vsDemoRelease (cRoom + 0xC04 = 2) -> Stage Loading Screen.
        void hook_room_vs_demo_main_0x2081f8(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t room_addr = GPR_U32(ctx, 4);
            const uint32_t orig_ra = GPR_U32(ctx, 31);

            if (g_orig_room_vs_demo_main)
                g_orig_room_vs_demo_main(rdram, ctx, runtime);
            else
                ctx->pc = orig_ra;

            if (!g_skip_vs_preview_enabled.load(std::memory_order_relaxed) ||
                !is_valid_guest_ptr(room_addr, 0x14A0u))
                return;

            if (read_u32(rdram, room_addr + ROOM_OFF_INIT_STEP) != 1u)
                return;

            const uint32_t sub = read_u32(rdram, room_addr + ROOM_OFF_INIT_SUB);
            const uint32_t timer = read_u32(rdram, room_addr + ROOM_OFF_VS_TIMER);
            const uint16_t pad_p1 = read_u16(rdram, ADDR_RAW_PAD_P1);
            const uint16_t pad_p2 = read_u16(rdram, ADDR_RAW_PAD_P2);
            const bool start_held = ((pad_p1 | pad_p2) & RAW_PAD_START) != 0u;

            bool should_skip = false;
            {
                std::lock_guard<std::mutex> lock(g_vs_preview_mutex);
                const uint32_t masked_room = room_addr & PS2_RAM_MASK;
                if (g_vs_preview_last_room != masked_room ||
                    (sub <= 1u && timer == 0u && g_vs_preview_last_timer > 0u))
                {
                    g_vs_preview_last_room = masked_room;
                    g_vs_preview_seen_release = !start_held;
                }
                g_vs_preview_last_timer = timer;

                if (!start_held)
                {
                    g_vs_preview_seen_release = true;
                }
                else if (g_vs_preview_seen_release)
                {
                    should_skip = true;
                    g_vs_preview_seen_release = false;
                }
            }

            if (should_skip)
            {
                write_u32(rdram, room_addr + ROOM_OFF_INIT_SUB, 0u);
                write_u32(rdram, room_addr + ROOM_OFF_INIT_STEP, 2u);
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
                else if (key == "form_change_no_hit_cancel")
                    cfg.form_change_no_hit_cancel = (iv != 0);
                else if (key == "masamune_six_claws_guard")
                    cfg.masamune_six_claws_guard = (iv != 0);
                else if (key == "lock_on_enabled")
                    cfg.lock_on_enabled = (iv != 0);
                else if (key == "skip_vs_preview_enabled")
                    cfg.skip_vs_preview_enabled = (iv != 0);
                else if (key == "unlock_all_enabled")
                    cfg.unlock_all_enabled = (iv != 0);
                else if (key == "boss_difficulty")
                    cfg.boss_difficulty = std::clamp(iv, static_cast<int>(DIFF_EASY), static_cast<int>(DIFF_MAXIMUM));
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
        out << "# boss_difficulty: 0=Easy, 1=Normal, 2=Hard, 3=Extreme, 4=Maximum (True Boss)\n";
        out << "basara_full_grants_drive=" << (cfg.basara_full_grants_drive ? 1 : 0) << "\n";
        out << "boss_charge_enabled=" << (cfg.boss_charge_enabled ? 1 : 0) << "\n";
        out << "hyper_armor_enabled=" << (cfg.hyper_armor_enabled ? 1 : 0) << "\n";
        out << "form_change_no_hit_cancel=" << (cfg.form_change_no_hit_cancel ? 1 : 0) << "\n";
        out << "masamune_six_claws_guard=" << (cfg.masamune_six_claws_guard ? 1 : 0) << "\n";
        out << "lock_on_enabled=" << (cfg.lock_on_enabled ? 1 : 0) << "\n";
        out << "skip_vs_preview_enabled=" << (cfg.skip_vs_preview_enabled ? 1 : 0) << "\n";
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
        cfg.form_change_no_hit_cancel = g_form_change_no_hit_cancel.load(std::memory_order_relaxed);
        cfg.masamune_six_claws_guard = g_masamune_six_claws_guard.load(std::memory_order_relaxed);
        cfg.lock_on_enabled = g_lock_on_enabled.load(std::memory_order_relaxed);
        cfg.skip_vs_preview_enabled = g_skip_vs_preview_enabled.load(std::memory_order_relaxed);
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
                                            static_cast<int>(DIFF_MAXIMUM));

        g_basara_full_grants_drive.store(cfg.basara_full_grants_drive, std::memory_order_relaxed);
        g_boss_charge_enabled.store(cfg.boss_charge_enabled, std::memory_order_relaxed);
        g_hyper_armor_enabled.store(cfg.hyper_armor_enabled, std::memory_order_relaxed);
        g_form_change_no_hit_cancel.store(cfg.form_change_no_hit_cancel, std::memory_order_relaxed);
        g_masamune_six_claws_guard.store(cfg.masamune_six_claws_guard, std::memory_order_relaxed);
        g_lock_on_enabled.store(cfg.lock_on_enabled, std::memory_order_relaxed);
        g_skip_vs_preview_enabled.store(cfg.skip_vs_preview_enabled, std::memory_order_relaxed);
        g_unlock_all_enabled.store(cfg.unlock_all_enabled, std::memory_order_relaxed);
        g_boss_difficulty.store(clamped_diff, std::memory_order_relaxed);
        g_charge_duration_frames.store(std::clamp(cfg.charge_duration_frames, 6, 120), std::memory_order_relaxed);
        g_voice_mode.store(std::clamp(cfg.voice_mode, 0, 2), std::memory_order_relaxed);

        if (!cfg.lock_on_enabled)
            reset_lock_on_state();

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
        case DIFF_MAXIMUM:
            return "Maximum";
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
        t.boss_voices_loaded_count = g_boss_voices_loaded_count.load(std::memory_order_relaxed);
        t.unlock_all_applied_count = g_unlock_all_applied_count.load(std::memory_order_relaxed);
        t.hooked_count = g_hooked_count.load(std::memory_order_relaxed);
        return t;
    }

    Lock_On_Hud_State get_lock_on_hud_state()
    {
        std::lock_guard<std::mutex> lock(g_lock_on_mutex);
        return g_lock_on_hud;
    }

    bool apply_unlock_all_now(uint8_t *rdram)
    {
        return apply_unlock_all_internal(rdram);
    }

    void mix_host_voice_frames(int16_t *dst, size_t frames)
    {
        if (!dst || frames == 0u)
            return;
        if (g_active_host_voice_count.load(std::memory_order_acquire) == 0u)
            return;
        if (basara::settings::pauseOnMenu() && basara::settings::uiOverlayVisible())
            return;

        const float gain = std::clamp(basara::settings::sfxVolume(), 0.0f, 1.0f) * 0.95f;
        const int32_t gain_q12 = static_cast<int32_t>(gain * 4096.0f);

        std::lock_guard<std::mutex> lock(g_voice_play_mutex);
        if (g_active_host_voices.empty())
        {
            g_active_host_voice_count.store(0u, std::memory_order_release);
            return;
        }

        for (size_t v = 0u; v < g_active_host_voices.size();)
        {
            Active_Host_Voice &av = g_active_host_voices[v];
            if (!av.pcm_48k || av.cursor >= av.pcm_48k->size())
            {
                g_active_host_voices.erase(g_active_host_voices.begin() + static_cast<std::ptrdiff_t>(v));
                continue;
            }

            const std::vector<int16_t> &pcm = *av.pcm_48k;
            const size_t avail = pcm.size() - av.cursor;
            const size_t to_mix = std::min(frames, avail);

            if (gain_q12 > 0)
            {
                for (size_t i = 0u; i < to_mix; ++i)
                {
                    const int32_t sample = (static_cast<int32_t>(pcm[av.cursor + i]) * gain_q12) >> 12;
                    const int32_t l = std::clamp(static_cast<int32_t>(dst[i * 2u + 0u]) + sample, -32768, 32767);
                    const int32_t r = std::clamp(static_cast<int32_t>(dst[i * 2u + 1u]) + sample, -32768, 32767);
                    dst[i * 2u + 0u] = static_cast<int16_t>(l);
                    dst[i * 2u + 1u] = static_cast<int16_t>(r);
                }
            }

            av.cursor += to_mix;
            if (av.cursor >= pcm.size())
                g_active_host_voices.erase(g_active_host_voices.begin() + static_cast<std::ptrdiff_t>(v));
            else
                ++v;
        }

        g_active_host_voice_count.store(
            static_cast<uint32_t>(g_active_host_voices.size()), std::memory_order_release);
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
        {
            std::lock_guard<std::mutex> lock(g_voice_cache_mutex);
            g_voice_index_built = false;
            g_boss_charge_voice_index = {};
            g_boss_death_voice_index = {};
            g_boss_charge_pcm_cache.clear();
            g_boss_death_pcm_cache.clear();
        }
        {
            std::lock_guard<std::mutex> lock(g_voice_play_mutex);
            g_active_host_voices.clear();
            g_active_host_voice_count.store(0u, std::memory_order_release);
        }
        reset_lock_on_state();
        {
            std::lock_guard<std::mutex> lock(g_vs_preview_mutex);
            g_vs_preview_last_room = 0u;
            g_vs_preview_last_timer = 0u;
            g_vs_preview_seen_release = false;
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
        g_fn_check_pad = lookup_orig_fn(ADDR_CHECK_PAD);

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
        bind_hook(ADDR_DM_CK, g_orig_dm_ck, &hook_dm_ck_0x1f6258);
        bind_hook(ADDR_PL_RESURRECT_SUB, g_orig_pl_resurrect_sub, &hook_pl_resurrect_sub_0x1fbd28);
        bind_hook(ADDR_DMG_CALC, g_orig_dmg_calc, &hook_dmg_calc_0x1f7650);
        bind_hook(ADDR_ADD_DMG_TO_GAUGE, g_orig_add_dmg_to_gauge, &hook_add_dmg_to_gauge_0x1f7b30);
        bind_hook(ADDR_SET_PL_PAD_DATA, g_orig_set_pl_pad_data, &hook_set_pl_pad_data_0x1ea9a0);
        bind_hook(ADDR_CAMERA_NORMAL_MOVE, g_orig_camera_normal_move, &hook_camera_normal_move_0x10ac90);
        bind_hook(ADDR_CAMERA_SET_VIEW_POS, g_orig_camera_set_view_pos, &hook_camera_set_view_pos_0x10bff8);
        bind_hook(ADDR_CAMERA_UPDATE, g_orig_camera_update, &hook_camera_update_0x10bef0);
        bind_hook(ADDR_ROOM_VS_DEMO_MAIN, g_orig_room_vs_demo_main, &hook_room_vs_demo_main_0x2081f8);

        g_hooked_count.store(static_cast<uint32_t>(hooked), std::memory_order_relaxed);
        std::cerr << "[basara_boss_mod] SLPM_668.48: bound " << hooked << "/22 hooks"
                  << " (diff=" << get_difficulty_name(active_difficulty())
                  << ", helpers: alloc=" << (g_fn_mem_alloc ? "ok" : "miss")
                  << ", mtnReloc=" << (g_fn_mtn_offset_to_phys ? "ok" : "miss")
                  << ", plId=" << (g_fn_get_pl_id ? "ok" : "miss")
                  << ", room=" << (g_fn_get_p_room ? "ok" : "miss")
                  << ", delEff=" << (g_fn_del_atk_effect ? "ok" : "miss")
                  << ", plSe=" << (g_fn_pl_se_req_3d ? "ok" : "miss")
                  << ", sndSe=" << (g_fn_snd_se_req_3d ? "ok" : "miss")
                  << ", voice=" << (g_fn_play_voice ? "ok" : "miss")
                  << ", pad=" << (g_fn_check_pad ? "ok" : "miss") << ")"
                  << std::endl;
        return hooked;
    }
} // namespace basara::boss_mod
