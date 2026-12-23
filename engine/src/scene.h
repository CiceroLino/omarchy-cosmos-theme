#pragma once
#include <GLES3/gl3.h>
#include <stdbool.h>
#include "config.h"

struct view {               /* resources that depend on an output's size */
    int w, h;
    int rx, ry, rw, rh;     /* region that changes between frames, origin at bottom left */
    GLuint sky_tex, sky_fbo, field_tex, field_fbo;
    GLuint base_tex, hit_tex, light_tex, glow_tex;
};

enum scene_kind { SC_MAGNETAR, SC_HOLE, SC_HELIX, SC_SOMBRERO, SC_COUNT };
const char *scene_name(enum scene_kind k);
/* Scene from the background file name ("helix-live.webp"); -1 if it is not an engine background. */
int scene_from_background(const char *path);
/* Natural pace: the gas in the photos moves less than 1 px per second, more frames would not show. */
int scene_max_fps(enum scene_kind k, int wanted);

struct scene;
/* cycle: length of the closed cycle in s. event_seed 0 = unpredictable events. */
struct scene *scene_new(const struct config *cfg, enum scene_kind kind, double cycle, unsigned event_seed);
void scene_configure(struct scene *s, const struct config *cfg);
void scene_free(struct scene *s);
/* Back to instant zero, the still's pose. */
void scene_reset(struct scene *s);
/* Advance scene time. Paused time does not count. */
void scene_advance(struct scene *s, double dt);
/* partial: redraw only the v->r* region, the rest of the buffer is already right. */
void scene_draw(struct scene *s, struct view *v, GLuint fbo, float fade, bool partial);
void scene_trigger(struct scene *s, int type);
bool view_resize(struct scene *s, struct view *v, int w, int h);
void view_free(struct view *v);
const char *scene_event(const struct scene *s);
