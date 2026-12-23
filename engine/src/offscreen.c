/* Offscreen rendering: the stills, the loop and the measurements come from the same shader. */
#define _GNU_SOURCE
#include "offscreen.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "scene.h"

static EGLDisplay try_display(EGLenum platform, void *native) {
    PFNEGLGETPLATFORMDISPLAYEXTPROC get =
        (PFNEGLGETPLATFORMDISPLAYEXTPROC)(void *)eglGetProcAddress("eglGetPlatformDisplayEXT");
    EGLDisplay d = get ? get(platform, native, NULL) : EGL_NO_DISPLAY;
    return d != EGL_NO_DISPLAY && eglInitialize(d, NULL, NULL) ? d : EGL_NO_DISPLAY;
}

static bool context(void) {
    EGLDisplay d = EGL_NO_DISPLAY;
    PFNEGLQUERYDEVICESEXTPROC query = (PFNEGLQUERYDEVICESEXTPROC)(void *)eglGetProcAddress("eglQueryDevicesEXT");
    EGLDeviceEXT dev[8];
    EGLint n = 0;
    if (query && query(8, dev, &n))
        for (int i = 0; i < n && d == EGL_NO_DISPLAY; i++) d = try_display(EGL_PLATFORM_DEVICE_EXT, dev[i]);
    if (d == EGL_NO_DISPLAY) d = try_display(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY);
    if (d == EGL_NO_DISPLAY) return false;
    eglBindAPI(EGL_OPENGL_ES_API);
    EGLint ca[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE };
    EGLContext c = eglCreateContext(d, EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, ca);
    return c != EGL_NO_CONTEXT && eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, c);
}

static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

int offscreen_run(const struct config *cfg, const struct offscreen *o) {
    if (!context()) { fprintf(stderr, "cosmos: no EGL with OpenGL ES 3\n"); return 1; }
    fprintf(stderr, "cosmos: GPU: %s\n", (const char *)glGetString(GL_RENDERER));
    struct scene *s = scene_new(cfg, (enum scene_kind)o->scene, o->cycle, 7);
    struct view v = { 0 };
    if (!s || !view_resize(s, &v, o->w, o->h)) return 1;
    GLuint tex, fbo;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, o->w, o->h);
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);

    size_t stride = (size_t)o->w * 4, size = stride * (size_t)o->h;
    unsigned char *px = malloc(size);
    if (!px) return 1;
    scene_advance(s, o->time);
    if (o->event >= 0) { scene_trigger(s, o->event); scene_advance(s, o->event_time); }
    if (o->bench) { scene_draw(s, &v, fbo, 1, false); glFinish(); }
    double t0 = now();
    for (int f = 0; f < o->frames; f++) {
        if (f) scene_advance(s, 1. / o->fps);
        scene_draw(s, &v, fbo, 1, f > 0 || o->bench);
        if (o->bench) { glFinish(); continue; }
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, o->w, o->h, GL_RGBA, GL_UNSIGNED_BYTE, px);
        for (int y = o->h - 1; y >= 0; y--)
            if (fwrite(px + (size_t)y * stride, 1, stride, stdout) != stride) return 1;
    }
    if (o->bench) {
        double dt = (now() - t0) / o->frames * 1000;
        printf("%-10s %dx%d  %7.3f ms per frame  at %2d FPS = %5.2f%% of GPU time\n", scene_name((enum scene_kind)o->scene), o->w, o->h, dt,
               scene_max_fps((enum scene_kind)o->scene, 30), dt * scene_max_fps((enum scene_kind)o->scene, 30) / 10);
    }
    GLenum e = glGetError();
    if (e) fprintf(stderr, "cosmos: GL error 0x%x\n", e);
    free(px);
    view_free(&v);
    scene_free(s);
    return e ? 1 : 0;
}
