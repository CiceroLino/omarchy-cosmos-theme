#define _GNU_SOURCE
#include "config.h"
#include <ctype.h>
#include <dirent.h>
#include <limits.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

enum kind { F, I, B };
static const struct { const char *key; enum kind kind; size_t off; double lo, hi, def; } KEYS[] = {
#define K(name, kind, lo, hi, def) { #name, kind, offsetof(struct config, name), lo, hi, def }
    K(fps_high, I, 5, 240, 60), K(fps_eco, I, 5, 240, 30), K(fps_covered, I, 1, 240, 12),
    K(covered_threshold, F, 0, 1.01, 0.85), K(pause_fullscreen, B, 0, 1, 1), K(pause_locked, B, 0, 1, 1),
    K(fade_in, F, 0, 10, 1.6), K(fade_out, F, 0, 3, 0.35),
    K(star_size, F, 0.05, 0.60, 0.205), K(brightness, F, 0.1, 2, 1), K(halo, F, 0, 3, 1),
    K(field, F, 0, 3, 1), K(dust, F, 0, 4, 1), K(twinkle, F, 0, 3, 1),
    K(rotation_period, F, 20, 3600, 150), K(plasma_period, F, 5, 600, 27),
    K(pulse_period_min, F, 3, 120, 6), K(pulse_period_max, F, 3, 120, 12),
    K(pulse_intensity, F, 0, 0.20, 0.048),
    K(halo_period_min, F, 4, 120, 8), K(halo_period_max, F, 4, 120, 16),
    K(arc_period_min, F, 5, 600, 20), K(arc_period_max, F, 5, 600, 60),
    K(energy_period_min, F, 2, 120, 4), K(energy_period_max, F, 2, 120, 12),
    K(field_sway, F, 0, 45, 11), K(field_rotation, B, 0, 1, 0),
    K(window_opacity, F, 0.3, 1, 0.90), K(window_opacity_inactive, F, 0.3, 1, 0.84), K(window_blur, B, 0, 1, 1),
    K(events, B, 0, 1, 1), K(event_min, F, 5, 3600, 45), K(event_max, F, 5, 7200, 180),
    K(event_intensity, F, 0, 2, 1),
#undef K
};
#define NKEYS (sizeof(KEYS) / sizeof(*KEYS))

static void put(struct config *c, size_t i, double v) {
    void *p = (char *)c + KEYS[i].off;
    if (KEYS[i].kind == F) *(float *)p = (float)v;
    else if (KEYS[i].kind == I) *(int *)p = (int)v;
    else *(bool *)p = v != 0;
}

void config_defaults(struct config *c) {
    memset(c, 0, sizeof *c);
    c->quality = Q_ECO;
    c->on_battery = BAT_ECO;
    for (size_t i = 0; i < NKEYS; i++) put(c, i, KEYS[i].def);
}

static char *trim(char *s) {
    while (isspace((unsigned char)*s)) s++;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) *--e = 0;
    return s;
}

static int word(const char *v, const char *const *names) {
    for (int i = 0; names[i]; i++) if (!strcasecmp(v, names[i])) return i;
    return -1;
}

static void order(float *lo, float *hi) {
    if (*lo > *hi) { float t = *lo; *lo = *hi; *hi = t; }
}

bool config_load(struct config *c, const char *path) {
    FILE *f = fopen(path, "re");
    if (!f) return false;
    char line[512];
    int n = 0;
    while (fgets(line, sizeof line, f)) {
        n++;
        char *hash = strchr(line, '#');
        if (hash) *hash = 0;
        char *eq = strchr(line, '=');
        if (!eq) {
            if (*trim(line)) fprintf(stderr, "cosmos: %s:%d: line ignored\n", path, n);
            continue;
        }
        *eq = 0;
        char *key = trim(line), *val = trim(eq + 1);
        size_t len = strlen(val);
        if (len > 1 && *val == '"' && val[len - 1] == '"') { val[len - 1] = 0; val++; }
        if (!strcmp(key, "quality")) {
            int q = word(val, (const char *const[]){ "high", "eco", "static", NULL });
            if (q >= 0) c->quality = (enum quality)q;
            else fprintf(stderr, "cosmos: %s:%d: quality must be high, eco or static\n", path, n);
            continue;
        }
        if (!strcmp(key, "on_battery")) {
            int b = word(val, (const char *const[]){ "same", "eco", "static", NULL });
            if (b >= 0) c->on_battery = (enum battery)b;
            else fprintf(stderr, "cosmos: %s:%d: on_battery must be same, eco or static\n", path, n);
            continue;
        }
        size_t i = 0;
        while (i < NKEYS && strcmp(key, KEYS[i].key)) i++;
        if (i == NKEYS) {
            fprintf(stderr, "cosmos: %s:%d: unknown key '%s'\n", path, n, key);
            continue;
        }
        char *end;
        double v = !strcasecmp(val, "true") ? 1 : !strcasecmp(val, "false") ? 0 : strtod(val, &end);
        bool word_bool = !strcasecmp(val, "true") || !strcasecmp(val, "false");
        if (!word_bool && (end == val || *end || !(v >= KEYS[i].lo && v <= KEYS[i].hi))) {
            fprintf(stderr, "cosmos: %s:%d: %s outside %g to %g, keeping the previous value\n", path, n, key,
                    KEYS[i].lo, KEYS[i].hi);
            continue;
        }
        put(c, i, v);
    }
    fclose(f);
    order(&c->pulse_period_min, &c->pulse_period_max);
    order(&c->halo_period_min, &c->halo_period_max);
    order(&c->arc_period_min, &c->arc_period_max);
    order(&c->energy_period_min, &c->energy_period_max);
    order(&c->event_min, &c->event_max);
    return true;
}

const char *config_path(void) {
    static char path[PATH_MAX];
    const char *env = getenv("COSMOS_CONFIG"), *xdg = getenv("XDG_CONFIG_HOME"), *home = getenv("HOME");
    if (env && *env) snprintf(path, sizeof path, "%s", env);
    else if (xdg && *xdg) snprintf(path, sizeof path, "%s/cosmos/cosmos.conf", xdg);
    else snprintf(path, sizeof path, "%s/.config/cosmos/cosmos.conf", home ? home : "");
    return path;
}

static bool read_word(const char *dir, const char *name, const char *file, char *out, int n) {
    char p[PATH_MAX];
    snprintf(p, sizeof p, "%s/%s/%s", dir, name, file);
    FILE *f = fopen(p, "re");
    if (!f) return false;
    bool ok = fgets(out, n, f) != NULL;
    fclose(f);
    if (ok) out[strcspn(out, "\n")] = 0;
    return ok;
}

/* Battery only counts if there is a system battery and no power source connected. */
bool on_battery_power(void) {
    const char *dir = getenv("COSMOS_POWER_SUPPLY");
    if (!dir) dir = "/sys/class/power_supply";
    DIR *d = opendir(dir);
    if (!d) return false;
    bool battery = false, online = false;
    struct dirent *e;
    char v[64];
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.' || !read_word(dir, e->d_name, "type", v, sizeof v)) continue;
        if (!strcmp(v, "Battery")) {
            if (read_word(dir, e->d_name, "scope", v, sizeof v) && !strcmp(v, "Device")) continue;
            if (read_word(dir, e->d_name, "status", v, sizeof v) && !strcmp(v, "Discharging")) battery = true;
        } else if (read_word(dir, e->d_name, "online", v, sizeof v) && strcmp(v, "0")) online = true;
    }
    closedir(d);
    return battery && !online;
}
