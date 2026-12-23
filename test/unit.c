/* Tests for the Hyprland JSON reader and the configuration. */
#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "config.h"
#include "hypr.h"

static int fails;
#define CHECK(c, msg) do { bool ok_ = (c); printf("%s %s\n", ok_ ? "ok  " : "FAIL", msg); fails += !ok_; } while (0)

#define MON(extra) "[{\"id\":0,\"name\":\"DP-1\",\"description\":\"A, {\\\"x\\\"} ]\",\"width\":1920,\"height\":1080,\"x\":0,\"y\":0," \
    "\"activeWorkspace\":{\"id\":1,\"name\":\"1\"},\"specialWorkspace\":{\"id\":0,\"name\":\"\"},\"scale\":1.00,\"transform\":0" extra "}]"
#define CLI(ws, fs, geo) "[{\"address\":\"0x1\",\"mapped\":true,\"hidden\":false," geo ",\"workspace\":{\"id\":" ws ",\"name\":\"x\"}," \
    "\"title\":\"a \\\"b\\\" }]\",\"fullscreen\":" fs "}]"

int main(void) {
    struct hypr h = { .fd = -1 };
    hypr_parse(&h, MON(""), "[]");
    CHECK(h.n_out == 1 && !strcmp(h.out[0].name, "DP-1"), "reads the monitor despite quotes and braces in the text");
    CHECK(!h.out[0].fullscreen && h.out[0].covered == 0 && !h.locked, "empty desktop");
    hypr_parse(&h, MON(""), CLI("1", "2", "\"at\":[0,0],\"size\":[1920,1080]"));
    CHECK(h.out[0].fullscreen, "fullscreen on the visible workspace pauses");
    hypr_parse(&h, MON(""), CLI("2", "2", "\"at\":[0,0],\"size\":[1920,1080]"));
    CHECK(!h.out[0].fullscreen && h.out[0].covered == 0, "fullscreen on another workspace does not count");
    hypr_parse(&h, MON(""), CLI("1", "1", "\"at\":[10,36],\"size\":[1900,1034]"));
    CHECK(!h.out[0].fullscreen, "maximized is not fullscreen");
    CHECK(h.out[0].covered > .9f && h.out[0].covered < 1, "coverage of a single window with gaps");
    hypr_parse(&h, MON(""), CLI("1", "0", "\"at\":[0,0],\"size\":[960,1080]"));
    CHECK(fabsf(h.out[0].covered - .5f) < .02f, "half screen = 50%");
    hypr_parse(&h, MON(",\"solitaryBlockedBy\":[\"WINDOWED\",\"LOCK\"]"), "[]");
    CHECK(h.locked, "lock detected via solitaryBlockedBy");
    hypr_parse(&h, "[", "");
    hypr_parse(&h, "", "[{");
    hypr_parse(&h, "[{\"name\":\"X", "[{\"workspace\":{\"id\":");
    CHECK(true, "truncated JSON does not crash");

    char path[] = "/tmp/cosmos-conf-XXXXXX";
    int fd = mkstemp(path);
    FILE *f = fdopen(fd, "w");
    fputs("quality = eco # c\nrotation_period=180\npulse_intensity = 9\nevent_min = 200\nevent_max = 60\nevents = false\ngarbage\nxyz = 1\n", f);
    fclose(f);
    struct config c;
    config_defaults(&c);
    CHECK(c.star_size > .18f && c.star_size < .23f, "star between 18% and 23% of the height by default");
    if (!freopen("/dev/null", "w", stderr)) return 1;
    CHECK(config_load(&c, path), "file read");
    CHECK(c.quality == Q_ECO && c.rotation_period == 180, "values applied");
    CHECK(fabsf(c.pulse_intensity - .048f) < 1e-6f, "out-of-range value is rejected");
    CHECK(c.event_min == 60 && c.event_max == 200, "swapped minimum and maximum are fixed");
    CHECK(!c.events, "boolean");
    unlink(path);
    printf(fails ? "%d failure(s)\n" : "all good\n", fails);
    return fails != 0;
}
