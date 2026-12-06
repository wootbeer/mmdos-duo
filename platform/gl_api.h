/* gl_api.h - OpenGL for render.c: OpenGL ES 2 on Android, and on the PC desktop OpenGL 2.1
 * loaded through SDL (nothing links against the GL library). render.c sticks to what both have.
 * From Operation Carnage's src/sys/gl_api.h. */

#ifndef MMDOS_GL_API_H
#define MMDOS_GL_API_H

#ifdef __ANDROID__

#include <GLES2/gl2.h>
#define GL_SHADER_PREFIX "precision mediump float;\n"
static inline int glr_load(void) { return 1; }

#else

#include <SDL_opengl.h>

#define GL_SHADER_PREFIX "#version 120\n#define highp\n#define mediump\n#define lowp\n"

#define GL_FUNCTIONS(X) \
	X(PFNGLCREATESHADERPROC, glCreateShader) \
	X(PFNGLSHADERSOURCEPROC, glShaderSource) \
	X(PFNGLCOMPILESHADERPROC, glCompileShader) \
	X(PFNGLGETSHADERIVPROC, glGetShaderiv) \
	X(PFNGLGETSHADERINFOLOGPROC, glGetShaderInfoLog) \
	X(PFNGLDELETESHADERPROC, glDeleteShader) \
	X(PFNGLCREATEPROGRAMPROC, glCreateProgram) \
	X(PFNGLATTACHSHADERPROC, glAttachShader) \
	X(PFNGLBINDATTRIBLOCATIONPROC, glBindAttribLocation) \
	X(PFNGLLINKPROGRAMPROC, glLinkProgram) \
	X(PFNGLGETPROGRAMIVPROC, glGetProgramiv) \
	X(PFNGLGETPROGRAMINFOLOGPROC, glGetProgramInfoLog) \
	X(PFNGLUSEPROGRAMPROC, glUseProgram) \
	X(PFNGLDELETEPROGRAMPROC, glDeleteProgram) \
	X(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation) \
	X(PFNGLUNIFORM1IPROC, glUniform1i) \
	X(PFNGLUNIFORM1FPROC, glUniform1f) \
	X(PFNGLUNIFORM2FPROC, glUniform2f) \
	X(PFNGLUNIFORM3FPROC, glUniform3f) \
	X(PFNGLUNIFORM4FPROC, glUniform4f) \
	X(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer) \
	X(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray) \
	X(PFNGLDISABLEVERTEXATTRIBARRAYPROC, glDisableVertexAttribArray) \
	X(PFNGLACTIVETEXTUREPROC, glActiveTexture)

/* OpenGL 1.1 functions, loaded too so nothing links against the GL library */
typedef void (APIENTRY *gl_viewport_fn)(GLint, GLint, GLsizei, GLsizei);
typedef void (APIENTRY *gl_clearcolor_fn)(GLclampf, GLclampf, GLclampf, GLclampf);
typedef void (APIENTRY *gl_clear_fn)(GLbitfield);
typedef void (APIENTRY *gl_genTextures_fn)(GLsizei, GLuint *);
typedef void (APIENTRY *gl_deleteTextures_fn)(GLsizei, const GLuint *);
typedef void (APIENTRY *gl_bindTexture_fn)(GLenum, GLuint);
typedef void (APIENTRY *gl_texParameteri_fn)(GLenum, GLenum, GLint);
typedef void (APIENTRY *gl_texImage2D_fn)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *);
typedef void (APIENTRY *gl_texSubImage2D_fn)(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *);
typedef void (APIENTRY *gl_drawArrays_fn)(GLenum, GLint, GLsizei);
typedef void (APIENTRY *gl_enable_fn)(GLenum);
typedef void (APIENTRY *gl_blendFunc_fn)(GLenum, GLenum);
typedef void (APIENTRY *gl_colorMask_fn)(GLboolean, GLboolean, GLboolean, GLboolean);
typedef void (APIENTRY *gl_pixelStorei_fn)(GLenum, GLint);
typedef void (APIENTRY *gl_readPixels_fn)(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *);
typedef GLenum (APIENTRY *gl_getError_fn)(void);

#define GL_FUNCTIONS11(X) \
	X(gl_viewport_fn, glViewport) \
	X(gl_clearcolor_fn, glClearColor) \
	X(gl_clear_fn, glClear) \
	X(gl_genTextures_fn, glGenTextures) \
	X(gl_deleteTextures_fn, glDeleteTextures) \
	X(gl_bindTexture_fn, glBindTexture) \
	X(gl_texParameteri_fn, glTexParameteri) \
	X(gl_texImage2D_fn, glTexImage2D) \
	X(gl_texSubImage2D_fn, glTexSubImage2D) \
	X(gl_drawArrays_fn, glDrawArrays) \
	X(gl_enable_fn, glEnable) \
	X(gl_enable_fn, glDisable) \
	X(gl_blendFunc_fn, glBlendFunc) \
	X(gl_colorMask_fn, glColorMask) \
	X(gl_pixelStorei_fn, glPixelStorei) \
	X(gl_readPixels_fn, glReadPixels) \
	X(gl_getError_fn, glGetError)

#define GL_DECLARE(type, name) extern type p_##name;
GL_FUNCTIONS(GL_DECLARE)
GL_FUNCTIONS11(GL_DECLARE)
#undef GL_DECLARE

#define glCreateShader p_glCreateShader
#define glShaderSource p_glShaderSource
#define glCompileShader p_glCompileShader
#define glGetShaderiv p_glGetShaderiv
#define glGetShaderInfoLog p_glGetShaderInfoLog
#define glDeleteShader p_glDeleteShader
#define glCreateProgram p_glCreateProgram
#define glAttachShader p_glAttachShader
#define glBindAttribLocation p_glBindAttribLocation
#define glLinkProgram p_glLinkProgram
#define glGetProgramiv p_glGetProgramiv
#define glGetProgramInfoLog p_glGetProgramInfoLog
#define glUseProgram p_glUseProgram
#define glDeleteProgram p_glDeleteProgram
#define glGetUniformLocation p_glGetUniformLocation
#define glUniform1i p_glUniform1i
#define glUniform1f p_glUniform1f
#define glUniform2f p_glUniform2f
#define glUniform3f p_glUniform3f
#define glUniform4f p_glUniform4f
#define glVertexAttribPointer p_glVertexAttribPointer
#define glEnableVertexAttribArray p_glEnableVertexAttribArray
#define glDisableVertexAttribArray p_glDisableVertexAttribArray
#define glActiveTexture p_glActiveTexture
#define glViewport p_glViewport
#define glClearColor p_glClearColor
#define glClear p_glClear
#define glGenTextures p_glGenTextures
#define glDeleteTextures p_glDeleteTextures
#define glBindTexture p_glBindTexture
#define glTexParameteri p_glTexParameteri
#define glTexImage2D p_glTexImage2D
#define glTexSubImage2D p_glTexSubImage2D
#define glDrawArrays p_glDrawArrays
#define glEnable p_glEnable
#define glDisable p_glDisable
#define glBlendFunc p_glBlendFunc
#define glColorMask p_glColorMask
#define glPixelStorei p_glPixelStorei
#define glReadPixels p_glReadPixels
#define glGetError p_glGetError

/* load everything through SDL_GL_GetProcAddress; 0 if something is missing */
int glr_load(void);

#endif

#endif
