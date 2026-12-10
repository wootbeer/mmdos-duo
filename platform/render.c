/* render.c - shows the emulated PC's screen, the same on the PC and Android.
 *
 * With OpenGL (2.1 on the PC, GLES 2 on Android): each frame the 320x200 picture (or the
 * 640x400 text screen) is uploaded as a texture and drawn through the Screen filter (Off is a
 * sharp bilinear scale: square-edged pixels, smoothed only where a pixel edge falls between
 * two screen pixels), then the colour look and brightness, at 4:3 (Default), stretched or in
 * whole multiples (Integer). The shaders and the colour looks come from Operation Carnage's
 * src/sys/render.cpp (the same author's port); the LCD3x, CRT Lottes and xBR-lv2 filter bodies
 * are in screen_filters.h with their licence notices.
 *
 * Without OpenGL (no driver, SDL_VIDEODRIVER=dummy, or [video] opengl = 0): SDL_Renderer, nearest
 * scaling, the colour look and brightness done on the pixels; no screen filters.
 *
 * The overlay (touch controls, settings menu) is rectangles in output pixels, drawn over the
 * picture in a batch (OpenGL) or with SDL_RenderFillRectF.
 */
#include "../engine/osfile.h"
#include "platform.h"
#include "font8x16.h"
#include "gl_api.h"
#include <stdio.h>
#include <stdlib.h>
#ifndef GLAPIENTRY
#define GLAPIENTRY GL_APIENTRY                 /* GLES (Android) */
#endif
#include <string.h>
#include <math.h>

#include "screen_filters.h"

static SDL_Window *scr_win;
static SDL_GLContext scr_ctx;
static SDL_Renderer *scr_ren;
static SDL_Texture *scr_tex_text, *scr_tex_gfx;
static int sdl_gfx_w = 320, sdl_gfx_h = 200;
static int scr_gl;

/* ---------------- colour looks (as Operation Carnage) ---------------- */
typedef struct { float lift[3], gain[3], contrast, saturation; } ScrLook;
static const ScrLook scr_looks[LOOK_COUNT] = {
    { { 0, 0, 0 }, { 1, 1, 1 }, 1.00f, 1.00f },                          /* Default */
    { { 0, 0, 0 }, { 1, 1, 1 }, 1.08f, 1.35f },                           /* Vivid */
    { { 0.01f, 0, 0 }, { 1.06f, 1.00f, 0.88f }, 1.02f, 1.05f },           /* Warm */
    { { 0, 0, 0.01f }, { 0.92f, 1.00f, 1.08f }, 1.02f, 1.00f },           /* Cool */
    { { 0, 0.01f, 0.03f }, { 1.06f, 1.00f, 0.92f }, 1.12f, 0.90f },       /* Cinematic */
    { { 0.01f, 0.01f, 0.01f }, { 0.97f, 0.97f, 0.97f }, 0.95f, 0.70f },   /* Muted */
};

static const ScrLook *scr_look(void)
{
    int c = cfg_now.look;
    return &scr_looks[c >= 0 && c < LOOK_COUNT ? c : 0];
}

static float scr_brightness(void)
{
    int b = cfg_now.brightness;
    return (b < 50 ? 50 : b > 150 ? 150 : b) / 100.0f;
}

/* ---------------- where the picture goes ---------------- */
static int scr_src_w = 320;             /* the picture's width (the text screen counts as 320) */

int scr_wide_sides(void)
{
    /* 16:9 on 200 lines seen as 240 (4:3) or as 200 (square pixels) */
    return ((cfg_now.square ? 200 : 240) * 16 / 9 - 320) / 2;
}

void scr_rect(int w, int h, int *x, int *y, int *vw, int *vh)
{
    /* 4:3 as on a monitor of the time (320x200 seen as 320x240), or square pixels (16:10);
       a widescreen picture is wider in the same proportion */
    int ah = cfg_now.square ? 200 : 240, aw = scr_src_w;
    *vw = w; *vh = h;
    if (cfg_now.display == DISPLAY_INTEGER) {
        /* the biggest whole multiple of 320 x 240 (or 320 x 200) that fits */
        int n = w / aw < h / ah ? w / aw : h / ah;
        if (n >= 1) { *vw = aw * n; *vh = ah * n; }
        else if (w * ah > h * aw) *vw = h * aw / ah;
        else *vh = w * ah / aw;
    } else if (cfg_now.display != DISPLAY_STRETCH) {
        if (w * ah > h * aw) *vw = h * aw / ah;
        else *vh = w * ah / aw;
    }
    *x = (w - *vw) / 2;
    *y = (h - *vh) / 2;
}

int scr_is_gl(void) { return scr_gl; }

void scr_output_size(int *w, int *h)
{
    if (scr_gl) SDL_GL_GetDrawableSize(scr_win, w, h);
    else if (scr_ren) SDL_GetRendererOutputSize(scr_ren, w, h);
    else { *w = 640; *h = 480; }
}

/* ======================= OpenGL ======================= */

static const char *const glr_vertex_src =
    "attribute vec2 a_pos;\n"
    "varying vec2 v_uv;\n"
    "void main() {\n"
    "	v_uv = vec2(a_pos.x * 0.5 + 0.5, 0.5 - a_pos.y * 0.5);\n"
    "	gl_Position = vec4(a_pos, 0.0, 1.0);\n"
    "}\n";

/* what every picture shader starts with: the names the filters use, in GLSL 1.00 */
static const char *const glr_picture_header =
    "#ifdef GL_FRAGMENT_PRECISION_HIGH\n"
    "precision highp float;\n"
    "#endif\n"
    "uniform sampler2D Texture;\n"
    "uniform vec2 SourceSize;\n"
    "uniform vec4 TexRect;\n"
    "uniform vec2 OutputSize;\n"
    "varying vec2 v_uv;\n"
    "// Centre of the 1x pixel containing `pixel`, nearest.\n"
    "vec4 src_texel(vec2 pixel) {\n"
    "  vec2 p = clamp(floor(pixel), vec2(0.0), SourceSize - vec2(1.0));\n"
    "  vec2 t = (p + vec2(0.5)) / SourceSize;\n"
    "  return texture2D(Texture, mix(TexRect.xy, TexRect.zw, t));\n"
    "}\n"
    "#define FragColor gl_FragColor\n"
    "#define main filter_main\n";

/* Off: sharp bilinear, nearest-looking pixels smoothed only at their edges */
static const char *const glr_sharp_body =
    "uniform vec2 Prescale;\n"
    "void main() {\n"
    "	vec2 texel = v_uv * SourceSize;\n"
    "	vec2 range = 0.5 - 0.5 / Prescale;\n"
    "	vec2 d = fract(texel) - 0.5;\n"
    "	vec2 f = (d - clamp(d, -range, range)) * Prescale + 0.5;\n"
    "	FragColor = texture2D(Texture, (floor(texel) + f) / SourceSize);\n"
    "}\n";

/* Scanlines: each line full brightness through its middle, darker toward its edges */
static const char *const glr_scanline_body =
    "void main() {\n"
    "	vec2 px = v_uv * SourceSize;\n"
    "	vec3 c = src_texel(px).rgb;\n"
    "	float d = abs(fract(px.y) - 0.5) * 2.0;\n"
    "	float shade = 1.0 - 0.45 * d * d;\n"
    "	FragColor = vec4(min(c * shade * 1.08, vec3(1.0)), 1.0);\n"
    "}\n";

/* after the filter: the colour look and brightness */
static const char *const glr_picture_footer =
    "#undef main\n"
    "uniform vec3 Lift;\n"
    "uniform vec3 Gain;\n"
    "uniform float Contrast;\n"
    "uniform float Saturation;\n"
    "uniform float Brightness;\n"
    "void main() {\n"
    "	filter_main();\n"
    "	vec3 c = clamp(gl_FragColor.rgb, 0.0, 1.0);\n"
    "	c = (c - 0.5) * Contrast + 0.5;\n"
    "	float luma = dot(c, vec3(0.299, 0.587, 0.114));\n"
    "	c = mix(vec3(luma), c, Saturation);\n"
    "	c = c * Gain + Lift;\n"
    "	gl_FragColor = vec4(clamp(c * Brightness, 0.0, 1.0), 1.0);\n"
    "}\n";

/* the overlay: coloured triangles */
static const char *const glr_olay_vertex_src =
    "attribute vec2 a_pos;\n"
    "attribute vec4 a_color;\n"
    "varying vec4 v_color;\n"
    "void main() {\n"
    "	v_color = a_color;\n"
    "	gl_Position = vec4(a_pos, 0.0, 1.0);\n"
    "}\n";
static const char *const glr_olay_fragment_src =
    "varying vec4 v_color;\n"
    "void main() { gl_FragColor = v_color; }\n";

static const char *glr_dump_dir;        /* MMDOS_DUMP_SHADERS: write each shader as GLSL ES sees it */

static GLuint glr_compile(GLenum type, const char *src)
{
    const char *parts[2] = { GL_SHADER_PREFIX, src };
    if (glr_dump_dir) {
        static int n;
        char name[1100];
        snprintf(name, sizeof name, "%s/shader%03d.%s", glr_dump_dir, n++, type == GL_VERTEX_SHADER ? "vert" : "frag");
        FILE *f = eng_fopen(name, "w");
        if (f) { fprintf(f, "#version 100\nprecision mediump float;\n%s", src); fclose(f); }
    }
    GLuint s = glCreateShader(type);
    glShaderSource(s, 2, parts, NULL);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetShaderInfoLog(s, sizeof log, NULL, log);
        SDL_Log("shader: %s", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

static GLuint glr_link(const char *vs, const char *fs)
{
    GLuint v = glr_compile(GL_VERTEX_SHADER, vs), f = v ? glr_compile(GL_FRAGMENT_SHADER, fs) : 0;
    if (!f) { if (v) glDeleteShader(v); return 0; }
    GLuint p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glBindAttribLocation(p, 0, "a_pos");
    glBindAttribLocation(p, 1, "a_color");
    glLinkProgram(p);
    glDeleteShader(v);
    glDeleteShader(f);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetProgramInfoLog(p, sizeof log, NULL, log);
        SDL_Log("shader link: %s", log);
        glDeleteProgram(p);
        return 0;
    }
    return p;
}

/* the picture programs, one for each Screen filter, made when first used */
typedef struct {
    GLuint id;
    int tried;
    GLint source_size, tex_rect, output_size, prescale, lift, gain, contrast, saturation, brightness;
} GlrProgram;
static GlrProgram glr_programs[FILTER_COUNT];
static GLuint glr_tex_text, glr_tex_gfx, glr_olay_program;
static int glr_gfx_w = 320, glr_gfx_h = 200;      /* the graphics texture's size */

static void glr_build(GlrProgram *p, int filter)
{
    p->tried = 1;
    const char *body;
    char *own = NULL;
    switch (filter) {
    case FILTER_LCD: body = kLcd3xFragment; break;
    case FILTER_CRT:
    case FILTER_CRT_CURVED:
        body = kLottesFragment;
        if (filter == FILTER_CRT) {
            /* flat: Lottes' curvature at 0 (same length, so in place) */
            own = SDL_strdup(body);
            const char *defs[2] = { "#define warpX 0.031", "#define warpY 0.041" };
            for (int i = 0; own && i < 2; i++) {
                char *at = strstr(own, defs[i]);
                if (at) memcpy(at + strlen(defs[i]) - 5, "0.0  ", 5);
            }
            if (own) body = own;
        }
        break;
    case FILTER_SCANLINES: body = glr_scanline_body; break;
    case FILTER_XBR: body = kXbrFragment; break;
    default: body = glr_sharp_body; break;
    }
    size_t n = strlen(glr_picture_header) + strlen(body) + strlen(glr_picture_footer) + 1;
    char *fs = (char *)malloc(n);
    if (fs) {
        snprintf(fs, n, "%s%s%s", glr_picture_header, body, glr_picture_footer);
        p->id = glr_link(glr_vertex_src, fs);
        free(fs);
    }
    SDL_free(own);
    if (!p->id) return;
    GLuint id = p->id;
    glUseProgram(id);
    glUniform1i(glGetUniformLocation(id, "Texture"), 0);
    p->source_size = glGetUniformLocation(id, "SourceSize");
    p->tex_rect = glGetUniformLocation(id, "TexRect");
    p->output_size = glGetUniformLocation(id, "OutputSize");
    p->prescale = glGetUniformLocation(id, "Prescale");
    p->lift = glGetUniformLocation(id, "Lift");
    p->gain = glGetUniformLocation(id, "Gain");
    p->contrast = glGetUniformLocation(id, "Contrast");
    p->saturation = glGetUniformLocation(id, "Saturation");
    p->brightness = glGetUniformLocation(id, "Brightness");
}

static GLuint glr_texture(int w, int h)
{
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, NULL);
    return t;
}

/* make the GL objects (again, after Android lost the context); 0 if the basic ones fail */
static int glr_setup(void)
{
    for (int i = 0; i < FILTER_COUNT; i++) {
        if (glr_programs[i].id) glDeleteProgram(glr_programs[i].id);
        memset(&glr_programs[i], 0, sizeof glr_programs[i]);
    }
    if (glr_olay_program) glDeleteProgram(glr_olay_program);
    if (glr_tex_text) { glDeleteTextures(1, &glr_tex_text); glDeleteTextures(1, &glr_tex_gfx); }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glr_tex_text = glr_texture(640, 400);
    glr_tex_gfx = glr_texture(320, 200);
    glr_gfx_w = 320; glr_gfx_h = 200;
    glr_olay_program = glr_link(glr_olay_vertex_src, glr_olay_fragment_src);
    glr_build(&glr_programs[FILTER_OFF], FILTER_OFF);
    if (glr_dump_dir)                   /* checking: every filter, not just the one in use */
        for (int i = 1; i < FILTER_COUNT; i++) glr_build(&glr_programs[i], i);
    return glr_olay_program && glr_programs[FILTER_OFF].id && glGetError() == GL_NO_ERROR;
}

static const GLfloat glr_quad[] = { -1, -1, 1, -1, -1, 1, 1, 1 };

static void glr_picture(const uint8_t *rgb, int tw, int th, int text)
{
    int w, h;
    SDL_GL_GetDrawableSize(scr_win, &w, &h);
    glDisable(GL_BLEND);
    glViewport(0, 0, w, h);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    if (!text && (tw != glr_gfx_w || th != glr_gfx_h)) {      /* a widescreen or scaled picture, or back from one */
        glDeleteTextures(1, &glr_tex_gfx);
        glr_tex_gfx = glr_texture(tw, th);
        glr_gfx_w = tw; glr_gfx_h = th;
    }
    GLuint tex = text ? glr_tex_text : glr_tex_gfx;
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, tw, th, GL_RGB, GL_UNSIGNED_BYTE, rgb);

    int x, y, vw, vh;
    scr_rect(w, h, &x, &y, &vw, &vh);
    glViewport(x, h - y - vh, vw, vh);
    int filter = cfg_now.filter;
    if (filter < 0 || filter >= FILTER_COUNT) filter = FILTER_OFF;
    GlrProgram *p = &glr_programs[filter];
    if (!p->tried) glr_build(p, filter);
    if (!p->id) p = &glr_programs[FILTER_OFF];  /* this filter's shader doesn't work here */
    glUseProgram(p->id);
    glUniform2f(p->source_size, (GLfloat)tw, (GLfloat)th);
    glUniform4f(p->tex_rect, 0, 0, 1, 1);
    glUniform2f(p->output_size, (GLfloat)vw, (GLfloat)vh);
    if (p->prescale >= 0) {
        int nx = vw / tw, ny = vh / th;
        glUniform2f(p->prescale, (GLfloat)(nx > 1 ? nx : 1), (GLfloat)(ny > 1 ? ny : 1));
    }
    const ScrLook *g = scr_look();
    glUniform3f(p->lift, g->lift[0], g->lift[1], g->lift[2]);
    glUniform3f(p->gain, g->gain[0], g->gain[1], g->gain[2]);
    glUniform1f(p->contrast, g->contrast);
    glUniform1f(p->saturation, g->saturation);
    glUniform1f(p->brightness, scr_brightness());
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, glr_quad);
    glEnableVertexAttribArray(0);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glViewport(0, 0, w, h);
}

/* the overlay batch: 6 vertices a rectangle, x y and r g b a */
static GLfloat *glr_olay_pos;
static GLubyte *glr_olay_col;
static int glr_olay_n, glr_olay_cap;

static void glr_rect(float x, float y, float rw, float rh, Uint8 r, Uint8 g, Uint8 b, Uint8 a)
{
    if (glr_olay_n + 6 > glr_olay_cap) {
        int cap = glr_olay_cap ? glr_olay_cap * 2 : 6 * 4096;
        GLfloat *np = (GLfloat *)realloc(glr_olay_pos, sizeof *np * 2 * cap);
        if (!np) return;
        glr_olay_pos = np;
        GLubyte *nc = (GLubyte *)realloc(glr_olay_col, 4 * cap);
        if (!nc) return;
        glr_olay_col = nc;
        glr_olay_cap = cap;
    }
    float xs[6] = { x, x + rw, x, x + rw, x + rw, x }, ys[6] = { y, y, y + rh, y, y + rh, y + rh };
    for (int i = 0; i < 6; i++) {
        GLfloat *v = glr_olay_pos + (glr_olay_n + i) * 2;
        GLubyte *c = glr_olay_col + (glr_olay_n + i) * 4;
        v[0] = xs[i]; v[1] = ys[i];
        c[0] = r; c[1] = g; c[2] = b; c[3] = a;
    }
    glr_olay_n += 6;
}

static void glr_olay_flush(int w, int h)
{
    if (!glr_olay_n) return;
    for (int i = 0; i < glr_olay_n; i++) {      /* output pixels to clip space */
        GLfloat *v = glr_olay_pos + i * 2;
        v[0] = v[0] * 2.0f / w - 1.0f;
        v[1] = 1.0f - v[1] * 2.0f / h;
    }
    glViewport(0, 0, w, h);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(glr_olay_program);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, glr_olay_pos);
    glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, 0, glr_olay_col);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glDrawArrays(GL_TRIANGLES, 0, glr_olay_n);
    glDisableVertexAttribArray(1);
    glDisable(GL_BLEND);
    glr_olay_n = 0;
}

/* ======================= SDL_Renderer (no OpenGL) ======================= */

static uint8_t *sdl_graded;
static size_t sdl_graded_cap;

/* the colour look and brightness on the pixels, as the shader does it */
static const uint8_t *sdl_grade(const uint8_t *rgb, int n)
{
    const ScrLook *g = scr_look();
    float br = scr_brightness();
    if (g == &scr_looks[LOOK_DEFAULT] && br == 1.0f) return rgb;
    if ((size_t)n * 3 > sdl_graded_cap) {
        uint8_t *b = (uint8_t *)realloc(sdl_graded, (size_t)n * 3);
        if (!b) return rgb;
        sdl_graded = b; sdl_graded_cap = (size_t)n * 3;
    }
    /* the screens have few colours: remember the last one */
    uint8_t last_in[3] = { 0, 0, 0 }, last_out[3] = { 0, 0, 0 };
    int have = 0;
    for (int i = 0; i < n; i++) {
        const uint8_t *s = rgb + i * 3;
        uint8_t *d = sdl_graded + i * 3;
        if (have && s[0] == last_in[0] && s[1] == last_in[1] && s[2] == last_in[2]) { memcpy(d, last_out, 3); continue; }
        float c[3];
        for (int k = 0; k < 3; k++) c[k] = (s[k] / 255.0f - 0.5f) * g->contrast + 0.5f;
        float luma = c[0] * 0.299f + c[1] * 0.587f + c[2] * 0.114f;
        for (int k = 0; k < 3; k++) {
            float v = (luma + (c[k] - luma) * g->saturation) * g->gain[k] + g->lift[k];
            v *= br;
            d[k] = (uint8_t)(v <= 0 ? 0 : v >= 1 ? 255 : v * 255.0f + 0.5f);
        }
        memcpy(last_in, s, 3); memcpy(last_out, d, 3); have = 1;
    }
    return sdl_graded;
}

static void sdl_picture(const uint8_t *rgb, int tw, int th, int text)
{
    SDL_SetRenderDrawColor(scr_ren, 0, 0, 0, 255);
    SDL_RenderClear(scr_ren);
    if (!text && (tw != sdl_gfx_w || th != sdl_gfx_h)) {      /* a widescreen or scaled picture, or back from one */
        SDL_DestroyTexture(scr_tex_gfx);
        scr_tex_gfx = SDL_CreateTexture(scr_ren, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STREAMING, tw, th);
        sdl_gfx_w = tw; sdl_gfx_h = th;
    }
    SDL_Texture *t = text ? scr_tex_text : scr_tex_gfx;
    SDL_UpdateTexture(t, NULL, sdl_grade(rgb, tw * th), tw * 3);
    int w, h, x, y, vw, vh;
    SDL_GetRendererOutputSize(scr_ren, &w, &h);
    scr_rect(w, h, &x, &y, &vw, &vh);
    SDL_Rect dst = { x, y, vw, vh };
    SDL_RenderCopy(scr_ren, t, NULL, &dst);
}

/* ======================= both ======================= */

SDL_Window *scr_open(const char *title, int w, int h, Uint32 flags)
{
    glr_dump_dir = getenv("MMDOS_DUMP_SHADERS");
    if (cfg_now.opengl) {
#ifdef __ANDROID__
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
#else
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
#endif
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
        scr_win = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h, flags | SDL_WINDOW_OPENGL);
        if (scr_win) scr_ctx = SDL_GL_CreateContext(scr_win);
        if (scr_ctx && glr_load() && glr_setup()) {
            scr_gl = 1;
            SDL_GL_SetSwapInterval(1);
            typedef const GLubyte *(GLAPIENTRY *GetString)(GLenum);
            GetString gs = (GetString)SDL_GL_GetProcAddress("glGetString");
            if (gs) SDL_Log("OpenGL: %s, %s", (const char *)gs(GL_RENDERER), (const char *)gs(GL_VERSION));
            return scr_win;
        }
        SDL_Log("OpenGL not available (%s): plain picture, no screen filters", SDL_GetError());
        if (scr_ctx) SDL_GL_DeleteContext(scr_ctx);
        scr_ctx = NULL;
        if (scr_win) SDL_DestroyWindow(scr_win);
        scr_win = NULL;
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    scr_win = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h, flags);
    if (!scr_win) return NULL;
    scr_ren = SDL_CreateRenderer(scr_win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!scr_ren) scr_ren = SDL_CreateRenderer(scr_win, -1, 0);
    if (!scr_ren) { SDL_DestroyWindow(scr_win); scr_win = NULL; return NULL; }
    SDL_RendererInfo ri;
    if (SDL_GetRendererInfo(scr_ren, &ri) == 0) SDL_Log("renderer: %s", ri.name);
    scr_tex_text = SDL_CreateTexture(scr_ren, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STREAMING, 640, 400);
    scr_tex_gfx = SDL_CreateTexture(scr_ren, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STREAMING, 320, 200);
    sdl_gfx_w = 320; sdl_gfx_h = 200;
    SDL_SetRenderDrawBlendMode(scr_ren, SDL_BLENDMODE_BLEND);
    return scr_win;
}

void scr_context_restore(void)
{
    if (scr_gl) glr_setup();
}

void scr_picture(const uint8_t *rgb, int tw, int th)
{
    int text = tw == 640 && th == 400;
    scr_src_w = text ? 320 : tw;
    if (scr_gl) glr_picture(rgb, tw, th, text);
    else if (scr_ren) sdl_picture(rgb, tw, th, text);
}

void scr_picture_scaled(const uint8_t *rgb, int tw, int th, int n)
{
    if (n <= 1) { scr_picture(rgb, tw, th); return; }
    scr_src_w = tw / n;
    if (scr_gl) glr_picture(rgb, tw, th, 0);
    else if (scr_ren) sdl_picture(rgb, tw, th, 0);
}

int scr_refresh_hz(void)
{
    SDL_DisplayMode m;
    int d = scr_win ? SDL_GetWindowDisplayIndex(scr_win) : 0;
    if (SDL_GetCurrentDisplayMode(d < 0 ? 0 : d, &m) != 0) return 0;
    return m.refresh_rate;
}

void olay_rect(float x, float y, float w, float h, Uint8 r, Uint8 g, Uint8 b, Uint8 a)
{
    if (w <= 0 || h <= 0) return;
    if (scr_gl) glr_rect(x, y, w, h, r, g, b, a);
    else if (scr_ren) {
        SDL_SetRenderDrawColor(scr_ren, r, g, b, a);
        SDL_FRect q = { x, y, w, h };
        SDL_RenderFillRectF(scr_ren, &q);
    }
}

void olay_text(float x, float y, const char *t, float s, Uint8 r, Uint8 g, Uint8 b, Uint8 a)
{
    for (int i = 0; t[i]; i++) {
        unsigned char ch = (unsigned char)t[i];
        if (ch < 32 || ch > 126) continue;
        for (int row = 0; row < 16; row++) {
            uint8_t bits = font8x16[ch - 32][row];
            for (int c = 0; c < 8; c++) {
                if (!(bits & (0x80 >> c))) continue;
                int c1 = c;                     /* a run of set bits as one rectangle */
                while (c1 + 1 < 8 && (bits & (0x80 >> (c1 + 1)))) c1++;
                olay_rect(x + (i * 8 + c) * s, y + row * s, (c1 - c + 1) * s, s, r, g, b, a);
                c = c1;
            }
        }
    }
}

static void scr_save_shot(const char *path)
{
    int w, h;
    scr_output_size(&w, &h);
    SDL_Surface *sf = SDL_CreateRGBSurfaceWithFormat(0, w, h, 24, SDL_PIXELFORMAT_RGB24);
    if (!sf) return;
    int ok = 0;
    if (scr_gl) {
        uint8_t *px = (uint8_t *)malloc((size_t)w * h * 4);
        if (px) {
            glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px);
            for (int yy = 0; yy < h; yy++) {        /* GL rows run bottom up */
                const uint8_t *s = px + (size_t)(h - 1 - yy) * w * 4;
                uint8_t *d = (uint8_t *)sf->pixels + (size_t)yy * sf->pitch;
                for (int xx = 0; xx < w; xx++) { d[xx * 3] = s[xx * 4]; d[xx * 3 + 1] = s[xx * 4 + 1]; d[xx * 3 + 2] = s[xx * 4 + 2]; }
            }
            free(px);
            ok = 1;
        }
    } else ok = SDL_RenderReadPixels(scr_ren, NULL, SDL_PIXELFORMAT_RGB24, sf->pixels, sf->pitch) == 0;
    if (ok) SDL_SaveBMP(sf, path);
    SDL_FreeSurface(sf);
}

void scr_present(const char *shot)
{
    if (scr_gl) {
        int w, h;
        SDL_GL_GetDrawableSize(scr_win, &w, &h);
        glr_olay_flush(w, h);
        if (shot) scr_save_shot(shot);
        SDL_GL_SwapWindow(scr_win);
    } else if (scr_ren) {
        if (shot) scr_save_shot(shot);
        SDL_RenderPresent(scr_ren);
    }
}

void scr_close(void)
{
    if (scr_ctx) SDL_GL_DeleteContext(scr_ctx);
    if (scr_ren) SDL_DestroyRenderer(scr_ren);
    if (scr_win) SDL_DestroyWindow(scr_win);
    free(glr_olay_pos); free(glr_olay_col);
    free(sdl_graded); sdl_graded = NULL; sdl_graded_cap = 0;
    scr_ctx = NULL; scr_ren = NULL; scr_win = NULL;
}
