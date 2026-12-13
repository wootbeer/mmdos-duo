/* gl_api.c - loads the desktop OpenGL functions render.c uses (from Operation Carnage's
 * src/sys/gl_api.cpp). Android links GLES 2 directly. */
#ifndef __ANDROID__
#include "gl_api.h"
#include <SDL.h>

#define GL_DEFINE(type, name) type p_##name;
GL_FUNCTIONS(GL_DEFINE)
GL_FUNCTIONS11(GL_DEFINE)

int glr_load(void)
{
    int ok = 1;
#define GL_LOAD_ONE(type, name) \
    p_##name = (type)SDL_GL_GetProcAddress(#name); \
    if (!p_##name) { SDL_Log("OpenGL: missing %s", #name); ok = 0; }
    GL_FUNCTIONS(GL_LOAD_ONE)
    GL_FUNCTIONS11(GL_LOAD_ONE)
    return ok;
}
#else
typedef int gl_api_unused;              /* keeps the file from being empty */
#endif
