#pragma once

#include <cstdint>

class PS2Runtime;

namespace basara::boss_mod
{
    enum Voice_Mode : int
    {
        VOICE_MODE_BOSS_SE = 0,
        VOICE_MODE_BOSS_SE_AND_SHOUT = 1,
        VOICE_MODE_SHOUT_ONLY = 2
    };

    struct Boss_Mod_Config
    {
        bool basara_full_grants_drive = true;
        bool boss_charge_enabled = true;
        bool hyper_armor_enabled = true;
        bool action_cancel_enabled = true;
        int charge_duration_frames = 30;
        int cancel_grace_frames = 6;
        int voice_mode = VOICE_MODE_BOSS_SE_AND_SHOUT;
    };

    struct Boss_Mod_Telemetry
    {
        uint32_t drive_grants_count = 0u;
        uint32_t boss_charges_count = 0u;
        uint32_t action_cancels_count = 0u;
        uint32_t hooked_count = 0u;
    };

    void load_config();
    void save_config();
    void reset_defaults();

    Boss_Mod_Config get_config();
    void set_config(const Boss_Mod_Config &cfg);

    Boss_Mod_Telemetry get_telemetry();

    int apply_overrides(PS2Runtime &runtime);
} // namespace basara::boss_mod
