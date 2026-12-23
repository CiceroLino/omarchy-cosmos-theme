#pragma once
#include <stdbool.h>
#include "config.h"
struct offscreen { int w, h, frames, fps, event, scene; double time, cycle, event_time; bool bench; };
/* Writes raw RGBA frames to stdout, or measures the cost with bench. */
int offscreen_run(const struct config *cfg, const struct offscreen *o);
