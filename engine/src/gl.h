#pragma once
#include <GLES3/gl3.h>
#include <stdbool.h>
#define EMBED(sym, file) \
    __asm__(".section .rodata\n.balign 16\n" #sym ":\n.incbin \"" file "\"\n.byte 0\n" #sym "_end:\n.previous\n"); \
    extern const char sym[], sym##_end[];
/* lib: optional snippet inserted before the fragment shader. */
GLuint gl_program(const char *name, const char *vs, const char *lib, const char *fs);
bool gl_target(GLuint *tex, GLuint *fbo, int w, int h, GLenum format, GLint filter);
static inline GLint U(GLuint p, const char *n) { return glGetUniformLocation(p, n); }
