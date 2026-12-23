#pragma once
#include <stdbool.h>

struct hypr_output {
    char name[64];
    bool fullscreen;      /* a truly fullscreen window on this output */
    float covered;        /* fraction of the output covered by windows, 0 to 1 */
};

struct hypr {
    int fd;               /* events; -1 without Hyprland */
    char dir[256];
    char buf[8192];
    int len;
    bool locked, animations_off;
    bool shell_background;   /* Omarchy's shell recreated its background on top of ours */
    struct hypr_output out[16];
    int n_out;
};

void hypr_open(struct hypr *h);
void hypr_close(struct hypr *h);
/* Consumes events. true if something relevant changed and hypr_refresh is worth calling. */
bool hypr_read(struct hypr *h);
void hypr_refresh(struct hypr *h);
const struct hypr_output *hypr_find(const struct hypr *h, const char *name);
/* Exposed for the tests. */
void hypr_parse(struct hypr *h, const char *monitors, const char *clients);
