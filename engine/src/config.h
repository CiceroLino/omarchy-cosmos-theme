#pragma once
#include <stdbool.h>

enum quality { Q_HIGH, Q_ECO, Q_STATIC };
enum battery { BAT_SAME, BAT_ECO, BAT_STATIC };

struct config {
    enum quality quality;
    enum battery on_battery;
    int fps_high, fps_eco, fps_covered;
    float covered_threshold;
    bool pause_fullscreen, pause_locked;
    float fade_in, fade_out;

    float star_size, brightness, halo, field, dust, twinkle;
    float rotation_period, plasma_period, pulse_period_min, pulse_period_max, pulse_intensity;
    float field_sway;           /* degrees */
    bool field_rotation;
    float window_opacity, window_opacity_inactive;   /* read by the theme's hyprland.lua */
    bool window_blur;
    float halo_period_min, halo_period_max;
    float arc_period_min, arc_period_max, energy_period_min, energy_period_max;
    bool events;
    float event_min, event_max, event_intensity;
};

void config_defaults(struct config *c);
/* Reads key = value. An unknown key or invalid value only triggers a warning. */
bool config_load(struct config *c, const char *path);
/* $COSMOS_CONFIG or ~/.config/cosmos/cosmos.conf */
const char *config_path(void);
bool on_battery_power(void);
