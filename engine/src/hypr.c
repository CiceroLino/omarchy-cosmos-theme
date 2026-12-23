/* Hyprland state over IPC: fullscreen, coverage, lock and animations.
 * Read-only; never changes the compositor's configuration. */
#define _GNU_SOURCE
#include "hypr.h"
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

/* ---------- minimal JSON, read-only ---------- */
static const char *ws(const char *p) { while (*p == ' ' || *p == '\n' || *p == '\t' || *p == '\r') p++; return p; }

static const char *skip(const char *p) {
    p = ws(p);
    if (*p == '"') {
        for (p++; *p && *p != '"'; p++) if (*p == '\\' && p[1]) p++;
        return *p ? p + 1 : p;
    }
    if (*p == '{' || *p == '[') {
        int depth = 0;
        for (; *p; p++) {
            if (*p == '"') { p = skip(p) - 1; if (!*p) return p; continue; }
            if (*p == '{' || *p == '[') depth++;
            if ((*p == '}' || *p == ']') && --depth == 0) return p + 1;
        }
        return p;
    }
    while (*p && !strchr(",]} \n\t\r", *p)) p++;
    return p;
}

static const char *get(const char *obj, const char *key) {
    const char *p = ws(obj);
    size_t n = strlen(key);
    if (*p != '{') return NULL;
    p = ws(p + 1);
    while (*p == '"') {
        const char *k = p + 1, *e = skip(p);
        bool hit = (size_t)(e - k) == n + 1 && !strncmp(k, key, n);
        p = ws(e);
        if (*p != ':') return NULL;
        p = ws(p + 1);
        if (hit) return p;
        p = ws(skip(p));
        if (*p != ',') return NULL;
        p = ws(p + 1);
    }
    return NULL;
}

static double num(const char *v, double def) {
    if (!v) return def;
    if (!strncmp(v, "true", 4)) return 1;
    if (!strncmp(v, "false", 5)) return 0;
    char *e;
    double d = strtod(v, &e);
    return e == v ? def : d;
}

static const char *first(const char *arr) {
    const char *p = ws(arr);
    if (*p != '[') return NULL;
    p = ws(p + 1);
    return *p && *p != ']' ? p : NULL;
}

static const char *next(const char *item) {
    const char *p = ws(skip(item));
    return *p == ',' ? ws(p + 1) : NULL;
}

/* ---------- sockets ---------- */
static int dial(const struct hypr *h, const char *name) {
    struct sockaddr_un a = { .sun_family = AF_UNIX };
    if (!h->dir[0] || snprintf(a.sun_path, sizeof a.sun_path, "%s/%s", h->dir, name) >= (int)sizeof a.sun_path) return -1;
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    struct timeval tv = { .tv_usec = 250000 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    if (connect(fd, (struct sockaddr *)&a, sizeof a) < 0) { close(fd); return -1; }
    return fd;
}

static char *ask(const struct hypr *h, const char *cmd) {
    int fd = dial(h, ".socket.sock");
    if (fd < 0) return NULL;
    size_t cap = 65536, len = 0, n = strlen(cmd);
    char *b = malloc(cap);
    bool ok = b && send(fd, cmd, n, MSG_NOSIGNAL) == (ssize_t)n;
    while (ok) {
        if (len + 1 == cap) {
            char *nb = cap < (4u << 20) ? realloc(b, cap * 2) : NULL;
            if (!nb) { ok = false; break; }
            b = nb;
            cap *= 2;
        }
        ssize_t r = recv(fd, b + len, cap - len - 1, 0);
        if (r == 0) break;
        if (r < 0) { if (errno == EINTR) continue; ok = false; break; }
        len += (size_t)r;
    }
    close(fd);
    if (!ok || !len) { free(b); return NULL; }
    b[len] = 0;
    return b;
}

void hypr_open(struct hypr *h) {
    memset(h, 0, sizeof *h);
    h->fd = -1;
    const char *rt = getenv("XDG_RUNTIME_DIR"), *sig = getenv("HYPRLAND_INSTANCE_SIGNATURE");
    if (!rt || !sig || !*sig) return;
    if (snprintf(h->dir, sizeof h->dir, "%s/hypr/%s", rt, sig) >= (int)sizeof h->dir) { h->dir[0] = 0; return; }
    h->fd = dial(h, ".socket2.sock");
    if (h->fd >= 0) { fcntl(h->fd, F_SETFL, O_NONBLOCK); hypr_refresh(h); }
}

void hypr_close(struct hypr *h) { if (h->fd >= 0) close(h->fd); h->fd = -1; }

bool hypr_read(struct hypr *h) {
    bool hit = false;
    for (;;) {
        ssize_t r = recv(h->fd, h->buf + h->len, sizeof h->buf - 1 - (size_t)h->len, 0);
        if (r <= 0) {
            if (r == 0 || (errno != EAGAIN && errno != EINTR)) hypr_close(h);
            return hit;
        }
        h->len += (int)r;
        h->buf[h->len] = 0;
        char *s = h->buf, *nl;
        while ((nl = strchr(s, '\n'))) {
            *nl = 0;
            if (!strcmp(s, "openlayer>>omarchy-background")) h->shell_background = true;
            static const char *EV[] = { "workspace", "focusedmon", "activespecial", "fullscreen", "openwindow", "closewindow",
                "movewindow", "changefloatingmode", "monitor", "moveworkspace", "destroyworkspace", "configreloaded",
                "openlayer", "closelayer", "activewindow", "togglegroup", "minimized", "pin", NULL };
            for (int i = 0; EV[i] && !hit; i++) hit = !strncmp(s, EV[i], strlen(EV[i]));
            s = nl + 1;
        }
        h->len = (int)strlen(s);
        memmove(h->buf, s, (size_t)h->len + 1);
        if (h->len == (int)sizeof h->buf - 1) h->len = 0;   /* absurd line: discard */
    }
}

/* ---------- interpretation ---------- */
enum { GW = 64, GH = 36 };

void hypr_parse(struct hypr *h, const char *monitors, const char *clients) {
    h->n_out = 0;
    h->locked = false;
    for (const char *m = first(monitors); m && h->n_out < 16; m = next(m)) {
        struct hypr_output *o = &h->out[h->n_out++];
        memset(o, 0, sizeof *o);
        const char *name = get(m, "name");
        if (name && *name == '"') {
            size_t n = strcspn(name + 1, "\"");
            snprintf(o->name, sizeof o->name, "%.*s", (int)(n < 63 ? n : 63), name + 1);
        }
        /* Hyprland does not publish the lock; it shows up as the LOCK reason
         * (that is how omarchy-hyprland-session-locked detects it). */
        const char *why = get(m, "solitaryBlockedBy");
        for (const char *w = why ? first(why) : NULL; w; w = next(w)) if (!strncmp(w, "\"LOCK\"", 6)) h->locked = true;

        double scale = num(get(m, "scale"), 1), mx = num(get(m, "x"), 0), my = num(get(m, "y"), 0);
        double mw = num(get(m, "width"), 1) / scale, mh = num(get(m, "height"), 1) / scale;
        if ((int)num(get(m, "transform"), 0) & 1) { double t = mw; mw = mh; mh = t; }
        const char *aw = get(m, "activeWorkspace"), *sw = get(m, "specialWorkspace");
        double wsid = aw ? num(get(aw, "id"), -999) : -999, spid = sw ? num(get(sw, "id"), 0) : 0;
        unsigned char grid[GH][GW] = { { 0 } };
        for (const char *c = first(clients); c; c = next(c)) {
            const char *cw = get(c, "workspace");
            double id = cw ? num(get(cw, "id"), -998) : -998;
            if (!num(get(c, "mapped"), 1) || num(get(c, "hidden"), 0)) continue;
            if (id != wsid && !(spid != 0 && id == spid)) continue;
            if (num(get(c, "fullscreen"), 0) >= 2) o->fullscreen = true;   /* 1 is just maximized */
            const char *at = get(c, "at"), *sz = get(c, "size");
            const char *x = at ? first(at) : NULL, *w = sz ? first(sz) : NULL;
            if (!x || !w) continue;
            double x0 = (num(x, 0) - mx) / mw * GW, y0 = (num(next(x), 0) - my) / mh * GH;
            double x1 = x0 + num(w, 0) / mw * GW, y1 = y0 + num(next(w), 0) / mh * GH;
            for (int j = 0; j < GH; j++) for (int i = 0; i < GW; i++)
                if (i + .5 > x0 && i + .5 < x1 && j + .5 > y0 && j + .5 < y1) grid[j][i] = 1;
        }
        int sum = 0;
        for (int j = 0; j < GH; j++) for (int i = 0; i < GW; i++) sum += grid[j][i];
        o->covered = (float)sum / (GW * GH);
    }
}

void hypr_refresh(struct hypr *h) {
    char *m = ask(h, "j/monitors"), *c = ask(h, "j/clients"), *a = ask(h, "j/getoption animations:enabled");
    if (m && c) hypr_parse(h, m, c);
    if (a) h->animations_off = num(get(a, "bool"), num(get(a, "int"), 1)) == 0;
    free(m);
    free(c);
    free(a);
}

const struct hypr_output *hypr_find(const struct hypr *h, const char *name) {
    for (int i = 0; i < h->n_out; i++) if (!strcmp(h->out[i].name, name)) return &h->out[i];
    return NULL;
}
