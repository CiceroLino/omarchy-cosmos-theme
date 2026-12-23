/* Precomputed scenes: the heavy work happens once, when opening or changing resolution. */
#pragma once
#include "scene.h"
struct baked;
struct baked *baked_new(enum scene_kind kind, const char *vs_full);
void baked_free(struct baked *b);
/* v->sky_tex already holds the sky (black hole). */
bool baked_resize(struct baked *b, struct view *v);
void baked_draw(struct baked *b, struct view *v, const struct config *c, double tau, double cycle, bool live, GLuint fbo, float fade, bool partial);
