#define _GNU_SOURCE
#include "scene.h"
#include "baked.h"
#include "field_lines.h"
#include "gl.h"
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define TAU 6.283185307179586
#define DIST 20.0
#define SEGS 132          /* per arc */
#define TUFT_SEGS 12      /* tufts are short and almost straight */
#define FLOATS 10
#define CURVE_N 192

EMBED(sh_common, "shaders/common.glsl")
EMBED(sh_sky_v, "shaders/sky.vert")
EMBED(sh_sky_f, "shaders/sky.frag")
EMBED(sh_full_v, "shaders/full.vert")
EMBED(sh_space_f, "shaders/space.frag")
EMBED(sh_field_v, "shaders/field.vert")
EMBED(sh_field_f, "shaders/field.frag")
EMBED(sh_final_f, "shaders/final.frag")
EMBED(stars_bin, "src/stars.bin")

enum { EV_ARC, EV_PLASMA, EV_WAVE, EV_POLES, EV_COUNT };
static const char *EV_NAME[] = { "arc", "plasma", "wave", "poles" };

struct event { bool on; int type; double t, dur; float amp, a, b; };

struct scene {
    enum scene_kind kind;
    struct baked *baked;
    struct config cfg;
    double cycle, tau, next_event;
    bool live;                       /* long cycle: rotates; short: sways */
    uint64_t rng;
    struct event ev[2];
    GLuint p_sky, p_space, p_field, p_final;
    GLuint vao_none, vao_sky, vao_field, vbo_sky, vbo_field;
    int n_stars, n_twinkle, n_lines, n_long, n_arcs;
    GLuint vao_tuft;
    GLuint curves;
};

static uint64_t rnd64(uint64_t *s) {
    uint64_t z = (*s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
}
static double rnd(uint64_t *s) { return (double)(rnd64(s) >> 11) * 0x1p-53; }
static double range(uint64_t *s, double a, double b) { return a + (b - a) * rnd(s); }

/* ---------- GL ---------- */
static GLuint compile(GLenum type, const char *name, const char *lib, const char *src) {
    const char *parts[] = { "#version 300 es\n", sh_common, "\n", lib ? lib : "", src };
    GLuint sh = glCreateShader(type);
    glShaderSource(sh, 5, parts, NULL);
    glCompileShader(sh);
    GLint ok;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[4096];
        glGetShaderInfoLog(sh, sizeof log, NULL, log);
        fprintf(stderr, "cosmos: shader %s:\n%s\n", name, log);
        return 0;
    }
    return sh;
}

GLuint gl_program(const char *name, const char *vs, const char *lib, const char *fs) {
    GLuint v = compile(GL_VERTEX_SHADER, name, NULL, vs), f = compile(GL_FRAGMENT_SHADER, name, lib, fs);
    if (!v || !f) return 0;
    GLuint p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    glDeleteShader(v);
    glDeleteShader(f);
    GLint ok;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[4096];
        glGetProgramInfoLog(p, sizeof log, NULL, log);
        fprintf(stderr, "cosmos: link %s:\n%s\n", name, log);
        return 0;
    }
    return p;
}


/* ---------- field lines ---------- */
static void add(float **out, int *n, int *cap, const float v[FLOATS]) {
    if (*n == *cap) {
        *cap = *cap ? *cap * 2 : 512;
        *out = realloc(*out, sizeof(float) * FLOATS * (size_t)*cap);
        if (!*out) abort();
    }
    memcpy(*out + FLOATS * *n, v, sizeof(float) * FLOATS);
    ++*n;
}

typedef struct { float m[9]; } mat3;   /* column-major */
static mat3 mul(mat3 a, mat3 b);
static mat3 rot(int axis, double a);
static mat3 transpose(mat3 a);
static mat3 body_at(double field);

static float *build_lines(struct scene *s) {
    uint64_t r = 20140514;           /* field always the same */
    float *out = NULL;
    int n = 0, cap = 0;
    s->n_arcs = 0;
    for (int i = 0; i < N_LINES; i++) {
        const struct traced *l = &LINES[i];
        if (!l->open) s->n_arcs++;   /* closed ones come first in the table */
        double seed = rnd(&r), phase = rnd(&r);
        for (int k = 0; k < l->strands; k++) {
            float gap = k ? .006f + .0028f * l->width : .0f;
            float v[FLOATS] = { l->open == 2, 0, 0, k ? l->width * .55f : l->width, k ? l->gain * .34f : l->gain,
                                (float)(k ? fmod(seed + .137 * k, 1.) : seed), l->open ? 1 : 0, (float)i,
                                (float)(phase + k / 3.), gap };
            add(&out, &n, &cap, v);
        }
    }
    s->n_long = n;
    for (int i = 0; i < 230; i++) {  /* plasma tufts at the poles */
        double c = pow(rnd(&r), 1.6);
        float v[FLOATS] = { (float)(3.6 + 22. * c), (float)(rnd(&r) * TAU), 0, (float)range(&r, .7, 1.5),
                            (float)range(&r, .10, .30), (float)rnd(&r), 2, (float)(.10 + .34 * pow(rnd(&r), 2.0) + .10 * c), 0, 0 };
        add(&out, &n, &cap, v);
    }
    s->n_lines = n;
    return out;
}

/* Resample each arc by length, give it depth and bring it to the body frame. */
static GLuint build_curves(void) {
    enum { FINE = 1024 };
    float *tex = calloc((size_t)N_LINES * CURVE_N * 4, sizeof *tex);
    float (*f)[3] = malloc(sizeof(float[FINE][3]));
    if (!tex || !f) abort();
    mat3 inv = transpose(body_at(0));
    for (int i = 0; i < N_LINES; i++) {
        const struct traced *l = &LINES[i];
        int n = 0;
        while (n < MAX_PTS && (l->p[n][0] != 0 || l->p[n][1] != 0)) n++;
        double len = 0;
        for (int k = 0; k < FINE; k++) {              /* simple centripetal Catmull-Rom */
            float u = (float)k / (FINE - 1) * (float)(n - 1);
            int a = (int)u;
            if (a > n - 2) a = n - 2;
            float t = u - (float)a, xy[2];
            for (int c = 0; c < 2; c++) {
                float p1 = l->p[a][c], p2 = l->p[a + 1][c];
                float p0 = a > 0 ? l->p[a - 1][c] : 2 * p1 - p2, p3 = a < n - 2 ? l->p[a + 2][c] : 2 * p2 - p1;
                xy[c] = .5f * (2 * p1 + (p2 - p0) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t + (3 * p1 - p0 - 3 * p2 + p3) * t * t * t);
            }
            f[k][0] = (xy[0] - REF_CX) / REF_R;
            f[k][1] = -(xy[1] - REF_CY) / REF_R;
            if (k) len += hypot(f[k][0] - f[k - 1][0], f[k][1] - f[k - 1][1]);
        }
        double run = 0;
        for (int k = 0; k < FINE; k++) {
            double seg = k < FINE - 1 ? hypot(f[k + 1][0] - f[k][0], f[k + 1][1] - f[k][1]) : 0;
            double x = run / len, rho = hypot(f[k][0], f[k][1]);
            run += seg;
            double z = l->depth * (l->open ? x : sin(x * M_PI));
            /* Over the disc the arc goes around the surface instead of crossing it. */
            double need = rho < 1.10 ? sqrt(1.10 * 1.10 - rho * rho) : 0;
            double m = fabs(z), soft = sqrt((m - need) * (m - need) + .02);
            f[k][2] = (float)copysign(.5 * (m + need + soft) - .07, l->depth);
        }
        double want = 0;
        run = 0;
        for (int k = 0, j = 0; j < CURVE_N; j++) {
            want = len * j / (CURVE_N - 1);
            double seg = 0;
            while (k < FINE - 2) {
                seg = hypot(f[k + 1][0] - f[k][0], f[k + 1][1] - f[k][1]);
                if (run + seg >= want) break;
                run += seg;
                k++;
            }
            float t = seg > 0 ? (float)fmin(1, (want - run) / seg) : 0, q[3];
            for (int c = 0; c < 3; c++) q[c] = f[k][c] + (f[k + 1][c] - f[k][c]) * t;
            /* Undo the perspective: at pose zero, the projection lands on the image. */
            float persp = (float)((DIST - q[2]) / sqrt(DIST * DIST - 1));
            q[0] *= persp;
            q[1] *= persp;
            float *o = tex + ((size_t)i * CURVE_N + (size_t)j) * 4;
            for (int c = 0; c < 3; c++) o[c] = inv.m[c] * q[0] + inv.m[3 + c] * q[1] + inv.m[6 + c] * q[2];
        }
    }
    GLuint id;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA32F, CURVE_N, N_LINES);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, CURVE_N, N_LINES, GL_RGBA, GL_FLOAT, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    free(tex);
    free(f);
    return id;
}

/* ---------- lifecycle ---------- */
const char *scene_name(enum scene_kind k) { return (const char *[]){ "magnetar", "blackhole", "helix", "sombrero" }[k]; }

int scene_from_background(const char *path) {
    const char *base = strrchr(path, '/');
    base = base ? base + 1 : path;
    for (int k = 0; k < SC_COUNT; k++) {
        char want[32];
        snprintf(want, sizeof want, "%s-live", scene_name((enum scene_kind)k));
        if (strstr(base, want)) return k;
    }
    return -1;
}

int scene_max_fps(enum scene_kind k, int wanted) {
    int cap = k == SC_HELIX || k == SC_SOMBRERO ? 30 : wanted;
    return wanted < cap ? wanted : cap;
}

struct scene *scene_new(const struct config *cfg, enum scene_kind kind, double cycle, unsigned seed) {
    struct scene *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    s->cfg = *cfg;
    s->kind = kind;
    s->cycle = cycle;
    s->live = cycle >= 600;
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    s->rng = seed ? seed : (uint64_t)ts.tv_sec * 1000003u ^ (uint64_t)ts.tv_nsec;
    s->next_event = range(&s->rng, cfg->event_min, cfg->event_max);

    if (kind == SC_HELIX || kind == SC_SOMBRERO) {
        s->baked = baked_new(kind, sh_full_v);
        if (!s->baked) { scene_free(s); return NULL; }
        return s;
    }
    s->p_sky = gl_program("sky", sh_sky_v, NULL, sh_sky_f);
    s->p_space = gl_program("space", sh_full_v, NULL, sh_space_f);
    if (kind == SC_HOLE && !(s->baked = baked_new(kind, sh_full_v))) { scene_free(s); return NULL; }
    s->p_field = gl_program("field", sh_field_v, NULL, sh_field_f);
    s->p_final = gl_program("final", sh_full_v, NULL, sh_final_f);
    if (!s->p_sky || !s->p_space || !s->p_field || !s->p_final) { scene_free(s); return NULL; }

    glGenVertexArrays(1, &s->vao_none);
    glGenVertexArrays(1, &s->vao_sky);
    glGenVertexArrays(1, &s->vao_field);
    glGenBuffers(1, &s->vbo_sky);
    glGenBuffers(1, &s->vbo_field);

    const float *stars = (const float *)(const void *)stars_bin;
    s->n_stars = (int)((stars_bin_end - stars_bin - 1) / 32);
    while (s->n_twinkle < s->n_stars && stars[s->n_twinkle * 8 + 7] > .5f) s->n_twinkle++;
    glBindVertexArray(s->vao_sky);
    glBindBuffer(GL_ARRAY_BUFFER, s->vbo_sky);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)s->n_stars * 32, stars, GL_STATIC_DRAW);
    for (GLuint i = 0; i < 2; i++) {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, 4, GL_FLOAT, GL_FALSE, 32, (void *)(uintptr_t)(i * 16));
        glVertexAttribDivisor(i, 1);
    }

    s->curves = build_curves();
    float *lines = build_lines(s);
    glBindVertexArray(s->vao_field);
    glBindBuffer(GL_ARRAY_BUFFER, s->vbo_field);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)sizeof(float) * FLOATS * s->n_lines, lines, GL_STATIC_DRAW);
    free(lines);
    for (GLuint i = 0; i < 3; i++) {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, i < 2 ? 4 : 2, GL_FLOAT, GL_FALSE, 4 * FLOATS, (void *)(uintptr_t)(i * 16));
        glVertexAttribDivisor(i, 1);
    }
    glGenVertexArrays(1, &s->vao_tuft);
    glBindVertexArray(s->vao_tuft);
    for (GLuint i = 0; i < 3; i++) {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, i < 2 ? 4 : 2, GL_FLOAT, GL_FALSE, 4 * FLOATS, (void *)(uintptr_t)((unsigned)s->n_long * 4 * FLOATS + i * 16));
        glVertexAttribDivisor(i, 1);
    }
    glBindVertexArray(0);
    return s;
}

void scene_free(struct scene *s) {
    if (!s) return;
    baked_free(s->baked);
    GLuint p[] = { s->p_sky, s->p_space, s->p_field, s->p_final };
    for (int i = 0; i < 4; i++) if (p[i]) glDeleteProgram(p[i]);
    GLuint a[] = { s->vao_none, s->vao_sky, s->vao_field }, b[] = { s->vbo_sky, s->vbo_field };
    glDeleteVertexArrays(3, a);
    glDeleteBuffers(2, b);
    glDeleteVertexArrays(1, &s->vao_tuft);
    glDeleteTextures(1, &s->curves);
    free(s);
}

void scene_configure(struct scene *s, const struct config *cfg) {
    s->cfg = *cfg;
    if (s->next_event > cfg->event_max) s->next_event = range(&s->rng, cfg->event_min, cfg->event_max);
}

bool gl_target(GLuint *tex, GLuint *fbo, int w, int h, GLenum format, GLint filter) {
    glGenTextures(1, tex);
    glBindTexture(GL_TEXTURE_2D, *tex);
    glTexStorage2D(GL_TEXTURE_2D, 1, format, w, h);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, *fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, *tex, 0);
    return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

void view_free(struct view *v) {
    GLuint t[] = { v->sky_tex, v->field_tex, v->base_tex, v->hit_tex, v->light_tex, v->glow_tex }, f[] = { v->sky_fbo, v->field_fbo };
    glDeleteTextures(6, t);
    glDeleteFramebuffers(2, f);
    memset(v, 0, sizeof *v);
}

bool view_resize(struct scene *s, struct view *v, int w, int h) {
    view_free(v);
    v->w = w;
    v->h = h;
    v->rx = v->ry = 0;
    v->rw = w;
    v->rh = h;
    if (s->kind == SC_HELIX || s->kind == SC_SOMBRERO) return baked_resize(s->baked, v);
    if (!gl_target(&v->sky_tex, &v->sky_fbo, w, h, GL_RGBA16F, GL_NEAREST) ||
        (s->kind == SC_MAGNETAR && !gl_target(&v->field_tex, &v->field_fbo, w, h, GL_RGBA16F, GL_NEAREST))) {
        fprintf(stderr, "cosmos: the GPU does not accept an RGBA16F target of %dx%d\n", w, h);
        return false;
    }
    /* The sky is drawn only once per size. */
    glBindFramebuffer(GL_FRAMEBUFFER, v->sky_fbo);
    glViewport(0, 0, w, h);
    glDisable(GL_BLEND);
    glUseProgram(s->p_space);
    glUniform2f(U(s->p_space, "uRes"), (float)w, (float)h);
    glUniform1f(U(s->p_space, "uDust"), s->cfg.dust);
    glBindVertexArray(s->vao_none);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glUseProgram(s->p_sky);
    glUniform2f(U(s->p_sky, "uRes"), (float)w, (float)h);
    glUniform1f(U(s->p_sky, "uTwinkle"), -1.f);
    glUniform1f(U(s->p_sky, "uLoop"), 1.f);
    glBindVertexArray(s->vao_sky);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, s->n_stars);
    glDisable(GL_BLEND);
    if (s->baked) return baked_resize(s->baked, v);
    return glGetError() == GL_NO_ERROR;
}

/* ---------- events ---------- */
static void start(struct scene *s, struct event *e, int type, double scale) {
    static const double lo[] = { 14, 12, 11, 10 }, hi[] = { 24, 20, 15, 18 };
    e->on = true;
    e->type = type;
    e->t = 0;
    e->dur = range(&s->rng, lo[type], hi[type]);
    e->amp = (float)(range(&s->rng, .55, 1.) * scale);
    /* random arc; pole; azimuth */
    e->a = type == EV_ARC ? (float)(int)(rnd(&s->rng) * s->n_arcs) : (float)(rnd64(&s->rng) & 1);
    e->b = (float)rnd(&s->rng);
}

void scene_trigger(struct scene *s, int type) {
    start(s, &s->ev[0], type < 0 ? (int)(rnd(&s->rng) * EV_COUNT) : type % EV_COUNT, 1.);
}

const char *scene_event(const struct scene *s) { return s->kind == SC_MAGNETAR && s->ev[0].on ? EV_NAME[s->ev[0].type] : "-"; }

void scene_advance(struct scene *s, double dt) {
    s->tau = fmod(s->tau + dt, s->cycle);
    for (int i = 0; i < 2; i++) {
        struct event *e = &s->ev[i];
        if (e->on && (e->t += dt) >= e->dur) e->on = false;
    }
    if (!s->live || !s->cfg.events || s->kind != SC_MAGNETAR) return;
    if ((s->next_event -= dt) > 0) return;
    s->next_event = range(&s->rng, s->cfg.event_min, s->cfg.event_max);
    start(s, &s->ev[0], (int)(rnd(&s->rng) * EV_COUNT), 1.);
    /* Sometimes one phenomenon triggers another, as in a real crust rupture. */
    if (rnd(&s->rng) < .35) start(s, &s->ev[1], (s->ev[0].type + 1 + (int)(rnd(&s->rng) * 3)) % EV_COUNT, .6);
}

void scene_reset(struct scene *s) { s->tau = 0; s->ev[0].on = s->ev[1].on = false; }

static double smooth(double a, double b, double x) {
    x = (x - a) / (b - a);
    x = x < 0 ? 0 : x > 1 ? 1 : x;
    return x * x * (3 - 2 * x);
}

/* Rises slowly, dissipates even more slowly. */
static double envelope(double x) { return smooth(0, .24, x) * pow(1 - smooth(.20, 1, x), 1.4); }

/* ---------- drawing ---------- */
static mat3 mul(mat3 a, mat3 b) {
    mat3 r;
    for (int c = 0; c < 3; c++) for (int l = 0; l < 3; l++) {
        r.m[c * 3 + l] = 0;
        for (int k = 0; k < 3; k++) r.m[c * 3 + l] += a.m[k * 3 + l] * b.m[c * 3 + k];
    }
    return r;
}
static mat3 rot(int axis, double a) {
    float c = (float)cos(a), n = (float)sin(a);
    if (axis == 0) return (mat3){ { 1, 0, 0, 0, c, n, 0, -n, c } };
    if (axis == 1) return (mat3){ { c, 0, -n, 0, 1, 0, n, 0, c } };
    return (mat3){ { c, n, 0, -n, c, 0, 0, 0, 1 } };
}
static mat3 transpose(mat3 a) {
    mat3 r;
    for (int c = 0; c < 3; c++) for (int l = 0; l < 3; l++) r.m[c * 3 + l] = a.m[l * 3 + c];
    return r;
}

/* Rotation axis tilted as in the reference; the magnetic axis sits 5° off it. */
static mat3 tilt(void) { return mul(rot(2, -.478), rot(0, .17)); }
static mat3 body_at(double field) { return mul(mul(tilt(), rot(1, field)), rot(0, .087)); }

/* Frequency closest to the requested period that closes on the cycle. */
static double freq(const struct scene *s, double period) {
    double n = floor(s->cycle / period + .5);
    return (n < 1 ? 1 : n) / s->cycle;
}

static double wander(const struct scene *s, double lo, double hi) {
    double t = s->tau * TAU, mid = sqrt(lo * hi);
    return (.55 * sin(freq(s, mid) * t) + .28 * sin(freq(s, lo) * t) + .17 * sin(freq(s, hi) * t)) / .93;
}

void scene_draw(struct scene *s, struct view *v, GLuint fbo, float fade, bool partial) {
    if (s->baked) { baked_draw(s->baked, v, &s->cfg, s->tau, s->cycle, s->live, fbo, fade, partial); return; }
    const struct config *c = &s->cfg;
    double tau = s->tau, T = s->cycle;
    float w = (float)v->w, h = (float)v->h;
    double focal = c->star_size / 2 * sqrt(DIST * DIST - 1);
    float pulse = (float)(1 + c->pulse_intensity * wander(s, c->pulse_period_min, c->pulse_period_max));
    float halo = (float)(1 + .045 * wander(s, c->halo_period_min, c->halo_period_max));

    /* Blend at the end of the cycle: instant t dissolves into instant t - T. */
    double win = fmin(60, .5 * T), mixv = smooth(T - win, T, tau);
    double turns = s->live ? fmax(1, floor(T / c->rotation_period + .5)) / T : 1 / (double)c->rotation_period;
    double spin_a = TAU * turns * tau, spin_b = TAU * turns * (tau - T);
    /* The crust rotates; the field only sways around the reference image's pose,
     * so the arcs stay recognizable. field_rotation = true makes it rotate along. */
    double sway = c->field_sway * M_PI / 180;
    double field = !s->live ? .6 * sway * sin(TAU * tau / T)
                 : c->field_rotation ? spin_a
                 : sway * (.78 * sin(TAU * freq(s, 83) * tau) + .22 * sin(TAU * freq(s, 47) * tau));
    mat3 body = body_at(field);
    mat3 body_t = transpose(body);
    mat3 sa = transpose(mul(tilt(), rot(1, spin_a))), sb = transpose(mul(tilt(), rot(1, spin_b)));

    float boost[4] = { -9, 0, 0, 0 }, pole[3] = { 0, 0, 0 }, eject[4] = { 0, 0, 0, 0 }, wave[4] = { 0, 0, 1, 0 };
    for (int i = 0; i < 2; i++) {
        struct event *e = &s->ev[i];
        if (!e->on) continue;
        double x = e->t / e->dur, env = envelope(x) * e->amp * c->event_intensity;
        int k = e->a > .5f;
        switch (e->type) {
        case EV_ARC:
            boost[0] = e->a;
            boost[1] = (float)(1.5 * env);
            boost[2] = (float)(e->b > .5 ? smooth(.02, .9, x) : 1 - smooth(.02, .9, x));
            boost[3] = (float)(1.3 * env);
            break;
        case EV_PLASMA:
            eject[0] = (float)k;
            eject[1] = (float)(.80 * pow(x, .8));
            eject[2] = (float)(4.0 * env);
            eject[3] = (float)(e->b * TAU);
            pole[k] += (float)(.9 * env);
            break;
        case EV_WAVE:
            wave[0] = (float)(.55 + 4.2 * pow(x, .85));
            wave[1] = (float)(.17 * env * (1 - smooth(.5, 1, x)));
            wave[2] = (float)(.16 + .55 * x);
            wave[3] = (float)((e->b - .5) * TAU);
            break;
        default:
            pole[k] += (float)(1.0 * env);
            pole[!k] += (float)(.35 * env);
        }
    }

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glBindFramebuffer(GL_FRAMEBUFFER, v->field_fbo);
    glViewport(0, 0, v->w, v->h);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);

    GLuint p = s->p_sky;
    if (c->twinkle > 0) {
        glUseProgram(p);
        glUniform2f(U(p, "uRes"), w, h);
        glUniform1f(U(p, "uTime"), (float)tau);
        glUniform1f(U(p, "uLoop"), (float)T);
        glUniform1f(U(p, "uTwinkle"), .55f * c->twinkle);
        glBindVertexArray(s->vao_sky);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, s->n_twinkle);
    }

    p = s->p_field;
    glUseProgram(p);
    glUniform2f(U(p, "uRes"), w, h);
    glUniformMatrix3fv(U(p, "uBody"), 1, GL_FALSE, body.m);
    glUniform1f(U(p, "uTime"), (float)tau);
    glUniform1f(U(p, "uLoop"), (float)T);
    glUniform1f(U(p, "uFocal"), (float)focal);
    glUniform1f(U(p, "uDist"), DIST);
    glUniform1f(U(p, "uSegs"), SEGS);
    glUniform1f(U(p, "uOsc"), 1);
    glUniform2f(U(p, "uArc"), c->arc_period_min, c->arc_period_max);
    glUniform2f(U(p, "uEnergy"), c->energy_period_min, c->energy_period_max);
    glUniform4fv(U(p, "uBoost"), 1, boost);
    glUniform3fv(U(p, "uPole"), 1, pole);
    glUniform4fv(U(p, "uEject"), 1, eject);
    glUniform1f(U(p, "uPulse"), pulse);
    glUniform1f(U(p, "uFieldGain"), c->field);
    glUniform1f(U(p, "uPxR"), (float)(focal / DIST * h));
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, s->curves);
    glUniform1i(U(p, "uCurve"), 0);
    glBindVertexArray(s->vao_field);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 2 * (SEGS + 1), s->n_long);
    glUniform1f(U(p, "uSegs"), TUFT_SEGS);
    glBindVertexArray(s->vao_tuft);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 2 * (TUFT_SEGS + 1), s->n_lines - s->n_long);
    glDisable(GL_BLEND);

    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, v->w, v->h);
    p = s->p_final;
    glUseProgram(p);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, v->sky_tex);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, v->field_tex);
    glUniform1i(U(p, "uSky"), 0);
    glUniform1i(U(p, "uField"), 1);
    glUniform2f(U(p, "uRes"), w, h);
    glUniformMatrix3fv(U(p, "uBody"), 1, GL_FALSE, body_t.m);
    glUniformMatrix3fv(U(p, "uSpinA"), 1, GL_FALSE, sa.m);
    glUniformMatrix3fv(U(p, "uSpinB"), 1, GL_FALSE, sb.m);
    glUniform1f(U(p, "uTA"), (float)tau);
    glUniform1f(U(p, "uTB"), (float)(tau - T));
    glUniform1f(U(p, "uMix"), (float)mixv);
    glUniform1f(U(p, "uPlasmaT"), c->plasma_period);
    glUniform1f(U(p, "uFocal"), (float)focal);
    glUniform1f(U(p, "uDist"), DIST);
    glUniform1f(U(p, "uPulse"), pulse);
    glUniform1f(U(p, "uHalo"), halo);
    glUniform1f(U(p, "uHaloGain"), c->halo);
    glUniform1f(U(p, "uFade"), fade);
    glUniform1f(U(p, "uExposure"), c->brightness);
    glUniform1f(U(p, "uDetail"), v->h > 1300 ? 1.f : 0.f);
    glUniform3fv(U(p, "uPole"), 1, pole);
    glUniform4fv(U(p, "uWave"), 1, wave);
    glBindVertexArray(s->vao_none);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
}
