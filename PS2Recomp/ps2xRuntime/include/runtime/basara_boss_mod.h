// SPDX-License-Identifier: GPL-3.0-or-later
// Boss Mode Mod for Sengoku Basara 2: Heroes PC Port (SLPM_668.48).
// Created 2026-12-29 by Schryzon, forked from krixsan/Sengoku-Basara-2-Heroes-Port-PC (PS2Recomp).
// Updated 2026-12-30: Added 4-tier Boss Mode difficulties, force-loaded ADPCM boss charge voices, and Extreme charge fake-out.
#pragma once

#include <cstddef>
#include <cstdint>

class PS2Runtime;

namespace basara::boss_mod
{
    enum Voice_Mode : int
    {
        VOICE_MODE_BOSS_CHARGE = 0,
        VOICE_MODE_BOSS_AND_SHOUT = 1,
        VOICE_MODE_SHOUT_ONLY = 2
    };

    enum Boss_Difficulty : int
    {
        DIFF_EASY = 0,
        DIFF_NORMAL = 1,
        DIFF_HARD = 2,
        DIFF_EXTREME = 3
    };

    struct Boss_Mod_Config
    {
        bool basara_full_grants_drive = true;
        bool boss_charge_enabled = true;
        bool hyper_armor_enabled = true;
        bool unlock_all_enabled = true;
        int boss_difficulty = DIFF_NORMAL;
        int charge_duration_frames = 30;
        int voice_mode = VOICE_MODE_BOSS_CHARGE;
    };

    struct Boss_Mod_Telemetry
    {
        uint32_t drive_grants_count = 0u;
        uint32_t boss_charges_count = 0u;
        uint32_t boss_mot_loaded_count = 0u;
        uint32_t boss_voices_loaded_count = 0u;
        uint32_t unlock_all_applied_count = 0u;
        uint32_t hooked_count = 0u;
    };

    void load_config();
    void save_config();
    void reset_defaults();

    Boss_Mod_Config get_config();
    void set_config(const Boss_Mod_Config &cfg);

    bool is_boss_mod_active();
    const char *get_difficulty_name(int diff);
    uint32_t get_activation_seq();

    Boss_Mod_Telemetry get_telemetry();

    bool apply_unlock_all_now(uint8_t *rdram);

    // Mixes active force-loaded 48 kHz boss charge voice clips into an interleaved stereo int16 stream.
    void mix_host_voice_frames(int16_t *dst, size_t frames);

    int apply_overrides(PS2Runtime &runtime);
} // namespace basara::boss_mod
