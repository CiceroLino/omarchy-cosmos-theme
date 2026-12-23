#define _GNU_SOURCE
#include "baked.h"
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <webp/decode.h>
#include "gl.h"

EMBED(sh_trace, "shaders/hole_trace.glsl")
EMBED(sh_map, "shaders/hole_map.frag")
EMBED(sh_base, "shaders/hole_base.frag")
EMBED(sh_disc, "shaders/disc.frag")
EMBED(sh_hole, "shaders/hole.frag")
EMBED(sh_blur, "shaders/blur.frag")
EMBED(sh_photo, "shaders/photo.frag")

struct baked {
    enum scene_kind kind;
    GLuint draw, map, base, blur, vao, disc, gas, stars, flow, detail;
};

static GLuint load(const char *name, const char *part, bool mip) {
    char self[PATH_MAX], path[PATH_MAX + 128];
    const char *env = getenv("COSMOS_SCENES"), *home = getenv("HOME");
    ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1);
    self[n > 0 ? n : 0] = 0;
    char *slash = strrchr(self, '/');
    if (slash) *slash = 0;
    FILE *f = NULL;
    for (int i = 0; i < 3 && !f; i++) {
        if (i == 0 && env) snprintf(path, sizeof path, "%s/%s-%s.webp", env, name, part);
        else if (i == 1) snprintf(path, sizeof path, "%s/../../scenes/%s-%s.webp", self, name, part);
        else if (i == 2) snprintf(path, sizeof path, "%s/.local/share/cosmos/scenes/%s-%s.webp", home ? home : "", name, part);
        else continue;
        f = fopen(path, "rbe");
    }
    if (!f) { fprintf(stderr, "cosmos: %s-%s.webp is missing; run install.sh again\n", name, part); return 0; }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    rewind(f);
    uint8_t *raw = size > 0 && size < (64 << 20) ? malloc((size_t)size) : NULL, *px = NULL;
    int w = 0, h = 0;
    if (raw && fread(raw, 1, (size_t)size, f) == (size_t)size) px = WebPDecodeRGBA(raw, (size_t)size, &w, &h);
    fclose(f);
    free(raw);
    if (!px) { fprintf(stderr, "cosmos: could not read %s\n", path); return 0; }
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    int levels = 1;
    if (mip) while ((w >> levels) > 8 && (h >> levels) > 8) levels++;
    glTexStorage2D(GL_TEXTURE_2D, levels, GL_RGBA8, w, h);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px);
    if (levels > 1) glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    WebPFree(px);
    return t;
}

struct baked *baked_new(enum scene_kind kind, const char *vs) {
    struct baked *b = calloc(1, sizeof *b);
    if (!b) return NULL;
    b->kind = kind;
    glGenVertexArrays(1, &b->vao);
    if (kind == SC_HOLE) {
        b->draw = gl_program("hole", vs, NULL, sh_hole);
        b->map = gl_program("hole_map", vs, sh_trace, sh_map);
        b->base = gl_program("hole_base", vs, sh_trace, sh_base);
        b->blur = gl_program("blur", vs, NULL, sh_blur);
        GLuint d = gl_program("disc", vs, NULL, sh_disc), fbo;
        if (!b->draw || !b->map || !b->base || !b->blur || !d) { baked_free(b); return NULL; }
        glGenTextures(1, &b->disc);
        glBindTexture(GL_TEXTURE_2D, b->disc);
        glTexStorage2D(GL_TEXTURE_2D, 8, GL_R8, 1024, 512);
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, b->disc, 0);
        glViewport(0, 0, 1024, 512);
        glDisable(GL_BLEND);
        glUseProgram(d);
        glBindVertexArray(b->vao);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glDeleteFramebuffers(1, &fbo);
        glDeleteProgram(d);
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        const char *ext = (const char *)glGetString(GL_EXTENSIONS);
        if (ext && strstr(ext, "GL_EXT_texture_filter_anisotropic")) glTexParameterf(GL_TEXTURE_2D, 0x84FE, 4.f);
    } else {
        const char *name = scene_name(kind);
        b->draw = gl_program("photo", vs, kind == SC_SOMBRERO ? "#define DISC\n" : NULL, sh_photo);
        b->gas = load(name, "gas", false);
        b->stars = load(name, "stars", false);
        b->flow = load(name, "flow", false);
        b->detail = load(name, "detail", true);
        if (b->detail) {    /* repeats around the turn; the disc does not repeat along the radius */
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
            if (kind == SC_HELIX) glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        }
        if (!b->draw || !b->gas || !b->stars || !b->flow || !b->detail) { baked_free(b); return NULL; }
    }
    return b;
}

void baked_free(struct baked *b) {
    if (!b) return;
    GLuint p[] = { b->draw, b->map, b->base, b->blur }, t[] = { b->disc, b->gas, b->stars, b->flow, b->detail };
    for (int i = 0; i < 4; i++) if (p[i]) glDeleteProgram(p[i]);
    glDeleteTextures(5, t);
    glDeleteVertexArrays(1, &b->vao);
    free(b);
}

/* In slices: no single command holds the GPU long enough to freeze the desktop. */
static void sliced(int w, int h) {
    glEnable(GL_SCISSOR_TEST);
    for (int y = 0; y < h; y += 48) {
        glScissor(0, y, w, 48);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glFlush();
    }
    glDisable(GL_SCISSOR_TEST);
}

static void bind(GLuint p, int unit, const char *name, GLuint tex) {
    glActiveTexture(GL_TEXTURE0 + (GLenum)unit);
    glBindTexture(GL_TEXTURE_2D, tex);
    glUniform1i(U(p, name), unit);
}

static void hole_pass(struct baked *b, struct view *v, float time, float bright, float pulse, float fade, bool linear) {
    GLuint p = b->draw;
    glUseProgram(p);
    bind(p, 0, "uHit", v->hit_tex);
    bind(p, 1, "uLight", v->light_tex);
    bind(p, 2, "uBase", v->base_tex);
    bind(p, 3, "uDisc", b->disc);
    bind(p, 4, "uGlow", v->glow_tex);
    glUniform2f(U(p, "uRes"), (float)v->w, (float)v->h);
    glUniform2f(U(p, "uOrigin"), (float)v->rx, (float)v->ry);
    glUniform1f(U(p, "uTime"), time);
    glUniform1f(U(p, "uBright"), bright);
    glUniform1f(U(p, "uPulse"), pulse);
    glUniform1f(U(p, "uFade"), fade);
    glUniform1f(U(p, "uLinear"), linear);
    glBindVertexArray(b->vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

bool baked_resize(struct baked *b, struct view *v) {
    /* Animated region, as a fraction of the screen. The rest is drawn once and stays. */
    int w = v->w, h = v->h;
    double hw, hh;                          /* half width and half height, in screen heights */
    if (b->kind == SC_HOLE) { hw = .54; hh = .26; }
    else if (b->kind == SC_HELIX) { hw = .66; hh = .50; }
    else { hw = .60; hh = .22; }
    v->rx = (int)fmax(0, floor(w * .5 - hw * h));
    v->ry = (int)fmax(0, floor(h * .5 - hh * h));
    v->rw = (int)fmin(w - v->rx, ceil(2 * hw * h));
    v->rh = (int)fmin(h - v->ry, ceil(2 * hh * h));
    if (b->kind != SC_HOLE) return true;

    glDisable(GL_BLEND);
    glBindVertexArray(b->vao);
    GLuint fbo;
    /* Sky and photon ring */
    if (!gl_target(&v->base_tex, &fbo, w, h, GL_RGBA16F, GL_NEAREST)) return false;
    glViewport(0, 0, w, h);
    glUseProgram(b->base);
    bind(b->base, 0, "uSky", v->sky_tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glUniform2f(U(b->base, "uRes"), (float)w, (float)h);
    sliced(w, h);
    glDeleteFramebuffers(1, &fbo);
    /* Crossing map */
    if (!gl_target(&v->hit_tex, &fbo, v->rw, v->rh, GL_RGBA32F, GL_NEAREST)) return false;
    glGenTextures(1, &v->light_tex);
    glBindTexture(GL_TEXTURE_2D, v->light_tex);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA32F, v->rw, v->rh);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, v->light_tex, 0);
    glDrawBuffers(2, (GLenum[]){ GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 });
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return false;
    glViewport(0, 0, v->rw, v->rh);
    glUseProgram(b->map);
    glUniform2f(U(b->map, "uRes"), (float)w, (float)h);
    glUniform2f(U(b->map, "uOrigin"), (float)v->rx, (float)v->ry);
    sliced(v->rw, v->rh);
    glDeleteFramebuffers(1, &fbo);
    /* Diffuse glow, from a frame of the disc itself */
    GLuint tmp;
    glGenTextures(1, &tmp);
    glBindTexture(GL_TEXTURE_2D, tmp);
    glTexStorage2D(GL_TEXTURE_2D, 8, GL_RGBA16F, w, h);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tmp, 0);
    glViewport(0, 0, w, h);
    hole_pass(b, v, 0, 1, 1, 1, true);
    glDeleteFramebuffers(1, &fbo);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tmp);
    glGenerateMipmap(GL_TEXTURE_2D);
    int gw = w / 4 > 1 ? w / 4 : 1, gh = h / 4 > 1 ? h / 4 : 1;
    if (!gl_target(&v->glow_tex, &fbo, gw, gh, GL_RGBA16F, GL_LINEAR)) return false;
    glViewport(0, 0, gw, gh);
    glUseProgram(b->blur);
    bind(b->blur, 0, "uSrc", tmp);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &tmp);
    /* The flat sky has done its job */
    glDeleteTextures(1, &v->sky_tex);
    glDeleteFramebuffers(1, &v->sky_fbo);
    v->sky_tex = v->sky_fbo = 0;
    return glGetError() == GL_NO_ERROR;
}

void baked_draw(struct baked *b, struct view *v, const struct config *c, double tau, double cycle, bool live, GLuint fbo, float fade, bool partial) {
    glDisable(GL_BLEND);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, v->w, v->h);
    if (partial) {
        glEnable(GL_SCISSOR_TEST);
        glScissor(v->rx, v->ry, v->rw, v->rh);
    }
    /* Everything closes every 20 s; the live loop only adds a slow breathing. */
    float t = (float)fmod(tau, 20);
    float pulse = 1.f + c->pulse_intensity * .8f * (float)(live ? sin(2 * M_PI * 740 * tau / cycle) * .7 + sin(2 * M_PI * 1130 * tau / cycle) * .3
                                                                : sin(2 * M_PI * tau / 10));
    if (b->kind == SC_HOLE) hole_pass(b, v, t, c->brightness, pulse, fade, false);
    else {
        GLuint p = b->draw;
        glUseProgram(p);
        bind(p, 0, "uGas", b->gas);
        bind(p, 1, "uStars", b->stars);
        bind(p, 2, "uFlow", b->flow);
        bind(p, 3, "uDetail", b->detail);
        glUniform2f(U(p, "uRes"), (float)v->w, (float)v->h);
        /* Covers the screen without distortion, whatever the monitor's aspect ratio. */
        double a = (double)v->w / v->h * 9 / 16;
        glUniform2f(U(p, "uScale"), a > 1 ? 1.f : (float)a, a > 1 ? (float)(1 / a) : 1.f);
        glUniform1f(U(p, "uTime"), t);
        glUniform4f(U(p, "uRegion"), (float)v->rx, (float)v->ry, (float)v->rw, (float)v->rh);
        glUniform1f(U(p, "uFade"), fade);
        glUniform1f(U(p, "uBright"), c->brightness);
        glUniform1f(U(p, "uMotion"), 1.f);
        glUniform1f(U(p, "uTwinkle"), .35f * c->twinkle);
        glBindVertexArray(b->vao);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    glDisable(GL_SCISSOR_TEST);
    glBindVertexArray(0);
}
