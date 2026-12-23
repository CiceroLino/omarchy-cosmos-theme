#pragma once
/* Drawing process: one surface per monitor, on the background layer. */
enum { RENDER_OK = 0, RENDER_FAIL = 1, RENDER_RESTART = 4 };
int render_run(int scene);
