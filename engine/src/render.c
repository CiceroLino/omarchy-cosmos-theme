#define _GNU_SOURCE
#include "render.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <errno.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/signalfd.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>
#include <wayland-egl.h>
#include "config.h"
#include "fractional-scale-v1.h"
#include "hypr.h"
#include "scene.h"
#include "viewporter.h"
#include "wlr-layer-shell-unstable-v1.h"

#define CYCLE 7200.0     /* 2 h: everything closes on this cycle, with no cut */

struct app;
struct output {
    struct output *next;
    struct app *app;
    uint32_t global;
    struct wl_output *wl;
    struct wl_surface *surface;
    struct zwlr_layer_surface_v1 *layer;
    struct wp_viewport *viewport;
    struct wp_fractional_scale_v1 *frac;
    struct wl_egl_window *win;
    EGLSurface egl;
    struct wl_callback *frame;
    struct view view;
    char name[64];
    int lw, lh, scale120, int_scale;
    bool configured, dirty, opaque, ready, paused, covered, dead;
    double due;
    int steady;             /* consecutive full frames with the same opacity */
};

struct app {
    int kind;
    PFNEGLSWAPBUFFERSWITHDAMAGEKHRPROC swap_damage;
    bool buffer_age;
    struct wl_display *dpy;
    struct wl_compositor *comp;
    struct zwlr_layer_shell_v1 *shell;
    struct wp_viewporter *viewporter;
    struct wp_fractional_scale_manager_v1 *fracman;
    struct output *outs;
    EGLDisplay egl;
    EGLContext ctx;
    EGLConfig conf;
    struct scene *scene;
    struct config cfg;
    struct hypr hypr;
    bool battery, quit, changed, hidden;
    double last, fade, fade_t0, fade_from, fade_to, fade_len;
    double cpu_ms;
    long frames;
    char status_path[256];
};

static double clk(clockid_t id) {
    struct timespec t;
    clock_gettime(id, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}
static double now(void) { return clk(CLOCK_MONOTONIC); }

/* ---------- outputs ---------- */
static void pixel_size(const struct output *o, int *w, int *h) {
    double s = o->scale120 ? o->scale120 / 120. : o->int_scale;
    *w = (int)lround(o->lw * s);
    *h = (int)lround(o->lh * s);
}

static void layer_configure(void *d, struct zwlr_layer_surface_v1 *l, uint32_t serial, uint32_t w, uint32_t h) {
    struct output *o = d;
    zwlr_layer_surface_v1_ack_configure(l, serial);
    if (!w || !h) return;
    if (o->lw != (int)w || o->lh != (int)h) o->dirty = true;
    o->lw = (int)w;
    o->lh = (int)h;
    o->configured = o->ready = true;
}
static void layer_closed(void *d, struct zwlr_layer_surface_v1 *l) { (void)l; ((struct output *)d)->dead = true; }
static const struct zwlr_layer_surface_v1_listener LAYER = { layer_configure, layer_closed };

static void frac_scale(void *d, struct wp_fractional_scale_v1 *f, uint32_t s) {
    (void)f;
    struct output *o = d;
    if (o->scale120 != (int)s) { o->scale120 = (int)s; o->dirty = true; o->ready = true; }
}
static const struct wp_fractional_scale_v1_listener FRAC = { frac_scale };

static void out_geometry(void *d, struct wl_output *w, int32_t a, int32_t b, int32_t c, int32_t e, int32_t f, const char *g, const char *h, int32_t i) {
    (void)d; (void)w; (void)a; (void)b; (void)c; (void)e; (void)f; (void)g; (void)h; (void)i;
}
static void out_mode(void *d, struct wl_output *w, uint32_t f, int32_t a, int32_t b, int32_t r) { (void)d; (void)w; (void)f; (void)a; (void)b; (void)r; }
static void out_done(void *d, struct wl_output *w) { (void)d; (void)w; }
static void out_scale(void *d, struct wl_output *w, int32_t s) {
    (void)w;
    struct output *o = d;
    if (o->int_scale != s) { o->int_scale = s; o->dirty = true; }
}
static void out_name(void *d, struct wl_output *w, const char *n) { (void)w; snprintf(((struct output *)d)->name, 64, "%s", n); }
static void out_desc(void *d, struct wl_output *w, const char *n) { (void)d; (void)w; (void)n; }
static const struct wl_output_listener OUTPUT = { out_geometry, out_mode, out_done, out_scale, out_name, out_desc };

static void output_surface(struct app *a, struct output *o) {
    if (o->surface) return;
    o->surface = wl_compositor_create_surface(a->comp);
    /* Clicks pass through: Omarchy's desktop double-click keeps working. */
    struct wl_region *none = wl_compositor_create_region(a->comp);
    wl_surface_set_input_region(o->surface, none);
    wl_region_destroy(none);
    if (a->viewporter) o->viewport = wp_viewporter_get_viewport(a->viewporter, o->surface);
    if (a->fracman && a->viewporter) {
        o->frac = wp_fractional_scale_manager_v1_get_fractional_scale(a->fracman, o->surface);
        wp_fractional_scale_v1_add_listener(o->frac, &FRAC, o);
    }
    o->layer = zwlr_layer_shell_v1_get_layer_surface(a->shell, o->surface, o->wl, ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND, "cosmos-wallpaper");
    zwlr_layer_surface_v1_set_size(o->layer, 0, 0);
    zwlr_layer_surface_v1_set_anchor(o->layer, 15);
    zwlr_layer_surface_v1_set_exclusive_zone(o->layer, -1);
    zwlr_layer_surface_v1_set_keyboard_interactivity(o->layer, 0);
    zwlr_layer_surface_v1_add_listener(o->layer, &LAYER, o);
    wl_surface_commit(o->surface);
}

static void output_unmap(struct app *a, struct output *o) {
    if (o->frame) wl_callback_destroy(o->frame);
    if (o->egl) {
        eglMakeCurrent(a->egl, o->egl, o->egl, a->ctx);
        view_free(&o->view);
        eglMakeCurrent(a->egl, EGL_NO_SURFACE, EGL_NO_SURFACE, a->ctx);
        eglDestroySurface(a->egl, o->egl);
    }
    if (o->win) wl_egl_window_destroy(o->win);
    if (o->frac) wp_fractional_scale_v1_destroy(o->frac);
    if (o->viewport) wp_viewport_destroy(o->viewport);
    if (o->layer) zwlr_layer_surface_v1_destroy(o->layer);
    if (o->surface) wl_surface_destroy(o->surface);
    o->frame = NULL;
    o->egl = NULL;
    o->win = NULL;
    o->frac = NULL;
    o->viewport = NULL;
    o->layer = NULL;
    o->surface = NULL;
    o->configured = o->ready = o->opaque = false;
    o->lw = o->lh = 0;
}

static void output_free(struct app *a, struct output *o) {
    output_unmap(a, o);
    if (wl_output_get_version(o->wl) >= WL_OUTPUT_RELEASE_SINCE_VERSION) wl_output_release(o->wl);
    else wl_output_destroy(o->wl);
    free(o);
}

static void reg_add(void *d, struct wl_registry *r, uint32_t id, const char *i, uint32_t v) {
    struct app *a = d;
    if (!strcmp(i, wl_compositor_interface.name)) a->comp = wl_registry_bind(r, id, &wl_compositor_interface, 4);
    else if (!strcmp(i, zwlr_layer_shell_v1_interface.name)) a->shell = wl_registry_bind(r, id, &zwlr_layer_shell_v1_interface, 1);
    else if (!strcmp(i, wp_viewporter_interface.name)) a->viewporter = wl_registry_bind(r, id, &wp_viewporter_interface, 1);
    else if (!strcmp(i, wp_fractional_scale_manager_v1_interface.name)) a->fracman = wl_registry_bind(r, id, &wp_fractional_scale_manager_v1_interface, 1);
    else if (!strcmp(i, wl_output_interface.name)) {
        struct output *o = calloc(1, sizeof *o);
        if (!o) return;
        o->app = a;
        o->global = id;
        o->int_scale = 1;
        o->wl = wl_registry_bind(r, id, &wl_output_interface, v < 4 ? v : 4);
        wl_output_add_listener(o->wl, &OUTPUT, o);
        o->next = a->outs;
        a->outs = o;
        if (a->scene && !a->hidden) output_surface(a, o);     /* monitor plugged in later */
    }
}
static void reg_del(void *d, struct wl_registry *r, uint32_t id) {
    (void)r;
    for (struct output *o = ((struct app *)d)->outs; o; o = o->next) if (o->global == id) o->dead = true;
}
static const struct wl_registry_listener REGISTRY = { reg_add, reg_del };

/* ---------- frames ---------- */
static void frame_done(void *d, struct wl_callback *cb, uint32_t t) {
    (void)t;
    struct output *o = d;
    wl_callback_destroy(cb);
    o->frame = NULL;
    o->ready = true;
}
static const struct wl_callback_listener FRAME = { frame_done };

static bool eco(const struct app *a) {
    return a->cfg.quality == Q_ECO || (a->battery && a->cfg.on_battery == BAT_ECO);
}
static int target_fps(const struct app *a, const struct output *o) {
    int f = scene_max_fps((enum scene_kind)a->kind, eco(a) ? a->cfg.fps_eco : a->cfg.fps_high);
    return o->covered && a->cfg.fps_covered < f ? a->cfg.fps_covered : f;
}

static bool draw(struct app *a, struct output *o) {
    int w, h;
    pixel_size(o, &w, &h);
    if (w < 1 || h < 1) return true;
    if (!o->win) {
        o->win = wl_egl_window_create(o->surface, w, h);
        o->egl = eglCreateWindowSurface(a->egl, a->conf, (EGLNativeWindowType)o->win, NULL);
        if (o->egl == EGL_NO_SURFACE) { fprintf(stderr, "cosmos: eglCreateWindowSurface failed\n"); return false; }
        o->dirty = true;
    }
    if (!eglMakeCurrent(a->egl, o->egl, o->egl, a->ctx)) return false;
    if (o->dirty) {
        eglSwapInterval(a->egl, 0);          /* pacing comes from the compositor and the FPS limit */
        wl_egl_window_resize(o->win, w, h, 0, 0);
        if (!view_resize(a->scene, &o->view, w, h)) return false;
        if (o->viewport) wp_viewport_set_destination(o->viewport, o->lw, o->lh);
        else wl_surface_set_buffer_scale(o->surface, o->int_scale);
        o->dirty = false;
        o->opaque = false;
        o->steady = 0;
    }
    bool full = a->fade >= 1;
    /* Outside the animated region nothing changes: if the returned buffer already holds a full frame,
     * redraw only the region, and the compositor recomposites only that too. */
    EGLint age = 0;
    if (a->buffer_age) eglQuerySurface(a->egl, o->egl, EGL_BUFFER_AGE_EXT, &age);
    bool part = full && age > 0 && age <= o->steady;
    scene_draw(a->scene, &o->view, 0, (float)a->fade, part);
    o->steady = full ? o->steady + 1 : 0;
    if (full != o->opaque) {                 /* opaque: the compositor skips what is underneath */
        struct wl_region *r = NULL;
        if (full) { r = wl_compositor_create_region(a->comp); wl_region_add(r, 0, 0, o->lw, o->lh); }
        wl_surface_set_opaque_region(o->surface, r);
        if (r) wl_region_destroy(r);
        o->opaque = full;
    }
    o->frame = wl_surface_frame(o->surface);
    wl_callback_add_listener(o->frame, &FRAME, o);
    o->ready = false;
    EGLint rect[] = { o->view.rx, o->view.ry, o->view.rw, o->view.rh };
    if (!(part && a->swap_damage ? a->swap_damage(a->egl, o->egl, rect, 1) : eglSwapBuffers(a->egl, o->egl))) {
        fprintf(stderr, "cosmos: eglSwapBuffers failed (0x%x)\n", eglGetError());
        return false;
    }
    a->frames++;
    return true;
}

/* ---------- policy ---------- */
static const char *why(const struct app *a, const struct output *o) {
    if (a->hypr.locked && a->cfg.pause_locked) return "locked";
    const struct hypr_output *h = hypr_find(&a->hypr, o->name);
    if (h && h->fullscreen && a->cfg.pause_fullscreen) return "fullscreen";
    return NULL;
}

static void policy(struct app *a) {
    for (struct output *o = a->outs; o; o = o->next) {
        const struct hypr_output *h = hypr_find(&a->hypr, o->name);
        bool c = h && h->covered >= a->cfg.covered_threshold, p = why(a, o) != NULL;
        if (c != o->covered || p != o->paused) a->changed = true;
        o->covered = c;
        o->paused = p;
    }
}

static void status(struct app *a, double dt) {
    if (!a->status_path[0]) return;
    char tmp[280];
    snprintf(tmp, sizeof tmp, "%s.tmp", a->status_path);
    FILE *f = fopen(tmp, "we");
    if (!f) return;
    fprintf(f, "scene=%s\npid=%d\ngpu=%s\nquality=%s\nfps=%.1f\ncpu_ms_per_frame=%.2f\nevent=%s\n", scene_name((enum scene_kind)a->kind), getpid(),
            (const char *)glGetString(GL_RENDERER), eco(a) ? "eco" : "high",
            dt > 0 ? (double)a->frames / dt : 0, a->frames ? a->cpu_ms / (double)a->frames : 0, scene_event(a->scene));
    for (struct output *o = a->outs; o; o = o->next) {
        const char *r = why(a, o);
        fprintf(f, "output.%s=%dx%d %s\n", o->name[0] ? o->name : "?", o->view.w, o->view.h,
                a->hidden ? "animations-off" : r ? r : o->ready ? "active" : o->covered ? "covered" : "active");
    }
    fclose(f);
    rename(tmp, a->status_path);
    a->frames = 0;
    a->cpu_ms = 0;
}

static void fade_to(struct app *a, double to, double len) {
    a->fade_from = a->fade;
    a->fade_to = to;
    a->fade_len = len;
    a->fade_t0 = now();
    if (len <= 0) a->fade = to;
}

static bool egl_init(struct app *a) {
    a->egl = eglGetPlatformDisplay(EGL_PLATFORM_WAYLAND_KHR, a->dpy, NULL);
    if (a->egl == EGL_NO_DISPLAY || !eglInitialize(a->egl, NULL, NULL)) return false;
    eglBindAPI(EGL_OPENGL_ES_API);
    EGLint attr[] = { EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8,
                      EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 0, EGL_NONE }, n = 0;
    EGLConfig all[64];
    if (!eglChooseConfig(a->egl, attr, all, 64, &n) || !n) return false;
    a->conf = all[0];
    for (int i = 0; i < n; i++) {             /* exactly 8 bits: the dither relies on it */
        EGLint r;
        eglGetConfigAttrib(a->egl, all[i], EGL_RED_SIZE, &r);
        if (r == 8) { a->conf = all[i]; break; }
    }
    /* Low priority: games, editor and compositor go first. */
    const char *ext = eglQueryString(a->egl, EGL_EXTENSIONS);
    if (ext && strstr(ext, "EGL_KHR_swap_buffers_with_damage"))
        a->swap_damage = (PFNEGLSWAPBUFFERSWITHDAMAGEKHRPROC)(void *)eglGetProcAddress("eglSwapBuffersWithDamageKHR");
    else if (ext && strstr(ext, "EGL_EXT_swap_buffers_with_damage"))
        a->swap_damage = (PFNEGLSWAPBUFFERSWITHDAMAGEKHRPROC)(void *)eglGetProcAddress("eglSwapBuffersWithDamageEXT");
    a->buffer_age = ext && (strstr(ext, "EGL_EXT_buffer_age") || strstr(ext, "EGL_KHR_partial_update"));
    bool prio = ext && strstr(ext, "EGL_IMG_context_priority");
    EGLint low[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_CONTEXT_PRIORITY_LEVEL_IMG, EGL_CONTEXT_PRIORITY_LOW_IMG, EGL_NONE };
    EGLint any[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE };
    a->ctx = eglCreateContext(a->egl, a->conf, EGL_NO_CONTEXT, prio ? low : any);
    if (a->ctx == EGL_NO_CONTEXT && prio) a->ctx = eglCreateContext(a->egl, a->conf, EGL_NO_CONTEXT, any);
    return a->ctx != EGL_NO_CONTEXT;
}

int render_run(int kind) {
    prctl(PR_SET_PDEATHSIG, SIGTERM);        /* no orphans if the supervisor dies */
    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set, SIGTERM);
    sigaddset(&set, SIGINT);
    sigaddset(&set, SIGHUP);
    sigaddset(&set, SIGUSR1);
    sigprocmask(SIG_BLOCK, &set, NULL);
    int sfd = signalfd(-1, &set, SFD_CLOEXEC | SFD_NONBLOCK);

    struct app a = { .kind = kind };
    int rc = RENDER_FAIL;
    config_defaults(&a.cfg);
    config_load(&a.cfg, config_path());
    a.battery = on_battery_power();
    const char *rt = getenv("XDG_RUNTIME_DIR");
    if (rt && snprintf(a.status_path, sizeof a.status_path, "%s/cosmos/status", rt) >= (int)sizeof a.status_path) a.status_path[0] = 0;

    a.dpy = wl_display_connect(NULL);
    if (!a.dpy) { fprintf(stderr, "cosmos: no Wayland session\n"); return RENDER_FAIL; }
    struct wl_registry *reg = wl_display_get_registry(a.dpy);
    wl_registry_add_listener(reg, &REGISTRY, &a);
    wl_display_roundtrip(a.dpy);
    wl_display_roundtrip(a.dpy);
    if (!a.comp || !a.shell) { fprintf(stderr, "cosmos: compositor without wlr-layer-shell\n"); goto end; }
    if (!egl_init(&a)) { fprintf(stderr, "cosmos: EGL with OpenGL ES 3 unavailable\n"); goto end; }
    if (!eglMakeCurrent(a.egl, EGL_NO_SURFACE, EGL_NO_SURFACE, a.ctx)) { fprintf(stderr, "cosmos: surfaceless context not supported\n"); goto end; }
    a.scene = scene_new(&a.cfg, (enum scene_kind)kind, CYCLE, 0);
    if (!a.scene) goto end;
    hypr_open(&a.hypr);
    policy(&a);
    for (struct output *o = a.outs; o; o = o->next) output_surface(&a, o);

    fade_to(&a, 1, a.cfg.fade_in);
    a.last = now();
    double stat_t = now(), slow_t = now(), refresh_at = 0;
    double sleep0 = clk(CLOCK_BOOTTIME) - now();
    bool first_status = true;
    for (;;) {
        for (struct output **pp = &a.outs; *pp;) {
            struct output *o = *pp;
            if (o->dead) { *pp = o->next; output_free(&a, o); }
            else pp = &o->next;
        }
        double t = now(), wait = 5;
        if (a.hypr.shell_background && !a.quit && !a.hidden) {
            /* On the same layer, the last one in stays on top. If the shell restarted,
             * its still covered us: recreate the surfaces and fade back in. */
            a.hypr.shell_background = false;
            for (struct output *o = a.outs; o; o = o->next) { output_unmap(&a, o); output_surface(&a, o); }
            a.fade = 0;
            fade_to(&a, 1, a.cfg.fade_in);
        }
        if (a.fade != a.fade_to) {
            double x = a.fade_len > 0 ? (t - a.fade_t0) / a.fade_len : 1;
            x = x > 1 ? 1 : x;
            a.fade = a.fade_from + (a.fade_to - a.fade_from) * x * x * (3 - 2 * x);
            if (x >= 1) a.fade = a.fade_to;
            wait = .05;
        }
        /* Animations disabled in Omarchy: freezing on an arbitrary frame looks odd.
         * The engine fades out, removes its surfaces and leaves the still, which is a chosen pose. */
        if (!a.quit && a.hypr.animations_off && !a.hidden) {
            if (a.fade_to != 0) fade_to(&a, 0, a.cfg.fade_out);
            else if (a.fade <= 0 || t - a.fade_t0 > a.fade_len + .3) {
                for (struct output *o = a.outs; o; o = o->next) output_unmap(&a, o);
                a.hidden = a.changed = true;
            }
        } else if (!a.quit && !a.hypr.animations_off && (a.hidden || a.fade_to != 1)) {
            if (a.hidden) {
                scene_reset(a.scene);               /* restart at the still's pose: no jump */
                for (struct output *o = a.outs; o; o = o->next) output_surface(&a, o);
                a.hidden = false;
                a.changed = true;
            }
            fade_to(&a, 1, a.cfg.fade_in);
        }
        if (a.quit && a.hidden) break;
        if (a.quit && (a.fade <= 0 || t - a.fade_t0 > a.fade_len + .2)) break;
        if (refresh_at > 0) {
            if (t >= refresh_at) { hypr_refresh(&a.hypr); policy(&a); refresh_at = 0; }
            else wait = fmin(wait, refresh_at - t);
        }
        if (t - slow_t >= 5) {
            slow_t = t;
            a.battery = on_battery_power();
            /* Resizing generates no event; and the lock only shows up here too. */
            if (a.hypr.fd >= 0) { hypr_refresh(&a.hypr); policy(&a); }
            else if (getenv("HYPRLAND_INSTANCE_SIGNATURE")) hypr_open(&a.hypr);
            /* Back from suspend: NVIDIA may have lost the textures. Start clean. */
            if (clk(CLOCK_BOOTTIME) - now() - sleep0 > 1) { rc = RENDER_RESTART; goto end; }
        }

        double dt = t - a.last;
        bool drew = false;
        for (struct output *o = a.outs; o; o = o->next) {
            if (!o->configured) continue;
            bool must = !o->view.w || o->dirty || (a.fade_to == 0 && a.fade != a.fade_to);
            if (!o->ready || (o->paused && !must)) continue;
            double period = 1. / target_fps(&a, o);
            if (!must && t < o->due - .0008) { wait = fmin(wait, o->due - t); continue; }
            if (!drew) {
                /* A long gap is a pause, not scene time: resume where it stopped. */
                scene_advance(a.scene, dt > fmax(.25, 2.5 * period) ? fmin(period, .05) : dt);
                a.last = t;
                drew = true;
            }
            double c0 = clk(CLOCK_THREAD_CPUTIME_ID);
            if (!draw(&a, o)) goto end;
            a.cpu_ms += (clk(CLOCK_THREAD_CPUTIME_ID) - c0) * 1000;
            o->due = o->due + period > t ? o->due + period : t + period;
            if (o->due > t + 2 * period) o->due = t + period;
        }
        t = now();
        if (t - stat_t >= 2 || (first_status && (drew || a.hidden)) || (a.changed && !first_status)) {
            status(&a, t - stat_t);
            stat_t = t;
            first_status = a.changed = false;
        }

        while (wl_display_prepare_read(a.dpy) != 0) wl_display_dispatch_pending(a.dpy);
        if (wl_display_flush(a.dpy) < 0 && errno != EAGAIN) { wl_display_cancel_read(a.dpy); goto end; }
        struct pollfd p[3] = { { wl_display_get_fd(a.dpy), POLLIN, 0 }, { sfd, POLLIN, 0 }, { a.hypr.fd, POLLIN, 0 } };
        struct timespec ts = { (time_t)wait, (long)(fmod(wait, 1) * 1e9) };
        int n = ppoll(p, 3, &ts, NULL);
        if (n > 0 && (p[0].revents & POLLIN)) wl_display_read_events(a.dpy);
        else wl_display_cancel_read(a.dpy);
        if (wl_display_dispatch_pending(a.dpy) < 0 || (n > 0 && (p[0].revents & (POLLERR | POLLHUP)))) {
            fprintf(stderr, "cosmos: the compositor closed the connection\n");
            goto end;
        }
        if (n > 0 && (p[2].revents & (POLLIN | POLLHUP)) && a.hypr.fd >= 0 && hypr_read(&a.hypr)) {
            double at = now() + .08;                    /* batch bursts of events */
            if (refresh_at == 0) refresh_at = at;
        }
        struct signalfd_siginfo si;
        while (read(sfd, &si, sizeof si) == sizeof si) {
            if (si.ssi_signo == SIGHUP) {
                config_defaults(&a.cfg);
                config_load(&a.cfg, config_path());
                scene_configure(a.scene, &a.cfg);
                policy(&a);
                for (struct output *o = a.outs; o; o = o->next) { o->dirty = true; o->due = 0; }
            } else if (si.ssi_signo == SIGUSR1) scene_trigger(a.scene, -1);
            else if (!a.quit) { a.quit = true; fade_to(&a, 0, a.cfg.fade_out); }
        }
    }
    rc = RENDER_OK;
end:
    if (a.status_path[0]) unlink(a.status_path);
    hypr_close(&a.hypr);
    if (a.egl) {
        while (a.outs) { struct output *o = a.outs; a.outs = o->next; output_free(&a, o); }
        if (a.scene) scene_free(a.scene);
        eglMakeCurrent(a.egl, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        eglTerminate(a.egl);
    }
    wl_display_flush(a.dpy);
    wl_display_disconnect(a.dpy);
    return rc;
}
