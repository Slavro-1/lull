#ifndef FUN_GL_LOADER_H
#define FUN_GL_LOADER_H

#include <stdbool.h>
#ifndef GL_GLEXT_PROTOTYPES
#define GL_GLEXT_PROTOTYPES
#endif
#include <GL/glcorearb.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void *(*FunGLProcFn)(const char *name);

typedef enum { FUN_GPU_DISCRETE, FUN_GPU_INTEGRATED, FUN_GPU_SOFTWARE } FunGpuTier;
typedef struct {
    int major, minor, glsl_version;
    bool has_compute, has_binding_layout, has_tex_storage, has_timer_query;
    FunGpuTier gpu_tier;
    char renderer[160], vendor[128], version[128];
} FunGLCaps;
const FunGLCaps *fun_gl_caps(void);
const char *fun_gpu_tier_name(FunGpuTier tier);
FunGpuTier fun_gpu_classify(const char *renderer, const char *vendor);
void fun_gl_blit_fbo(GLuint src, GLuint dst, GLint x, GLint y, GLint x1, GLint y1,
                     GLint dx, GLint dy, GLint dx1, GLint dy1, GLenum filter);
void fun_gl_blit_fbo_cover(GLuint src, int w, int h, GLuint dst, int dw, int dh);
void fun_gl_tex_storage_2d(GLenum target, GLenum fmt, GLsizei w, GLsizei h);
extern PFNGLBLITFRAMEBUFFERPROC fgl_BlitFramebuffer;
extern PFNGLUNIFORMBLOCKBINDINGPROC fgl_UniformBlockBinding;
extern PFNGLGETUNIFORMBLOCKINDEXPROC fgl_GetUniformBlockIndex;
bool fun_gl_load(FunGLProcFn loader);

/* Declared function pointers (prefixed fgl_ to avoid symbol clashes with libGL.so). */
extern PFNGLGENVERTEXARRAYSPROC             fgl_GenVertexArrays;
extern PFNGLBINDVERTEXARRAYPROC             fgl_BindVertexArray;
extern PFNGLDELETEVERTEXARRAYSPROC          fgl_DeleteVertexArrays;
extern PFNGLGENBUFFERSPROC                  fgl_GenBuffers;
extern PFNGLBINDBUFFERPROC                  fgl_BindBuffer;
extern PFNGLBINDBUFFERBASEPROC              fgl_BindBufferBase;
extern PFNGLBUFFERDATAPROC                  fgl_BufferData;
extern PFNGLBUFFERSUBDATAPROC               fgl_BufferSubData;
extern PFNGLDELETEBUFFERSPROC               fgl_DeleteBuffers;
extern PFNGLCREATESHADERPROC                fgl_CreateShader;
extern PFNGLSHADERSOURCEPROC                fgl_ShaderSource;
extern PFNGLCOMPILESHADERPROC               fgl_CompileShader;
extern PFNGLGETSHADERIVPROC                 fgl_GetShaderiv;
extern PFNGLGETSHADERINFOLOGPROC            fgl_GetShaderInfoLog;
extern PFNGLDELETESHADERPROC                fgl_DeleteShader;
extern PFNGLCREATEPROGRAMPROC               fgl_CreateProgram;
extern PFNGLATTACHSHADERPROC                fgl_AttachShader;
extern PFNGLLINKPROGRAMPROC                 fgl_LinkProgram;
extern PFNGLGETPROGRAMIVPROC                fgl_GetProgramiv;
extern PFNGLGETPROGRAMINFOLOGPROC           fgl_GetProgramInfoLog;
extern PFNGLUSEPROGRAMPROC                  fgl_UseProgram;
extern PFNGLDELETEPROGRAMPROC               fgl_DeleteProgram;
extern PFNGLGETUNIFORMLOCATIONPROC          fgl_GetUniformLocation;
extern PFNGLUNIFORM1IPROC                   fgl_Uniform1i;
extern PFNGLUNIFORM1FPROC                   fgl_Uniform1f;
extern PFNGLUNIFORM2FPROC                   fgl_Uniform2f;
extern PFNGLUNIFORM4FPROC                   fgl_Uniform4f;
extern PFNGLGENFRAMEBUFFERSPROC             fgl_GenFramebuffers;
extern PFNGLBINDFRAMEBUFFERPROC             fgl_BindFramebuffer;
extern PFNGLFRAMEBUFFERTEXTURE2DPROC        fgl_FramebufferTexture2D;
extern PFNGLCHECKFRAMEBUFFERSTATUSPROC      fgl_CheckFramebufferStatus;
extern PFNGLDELETEFRAMEBUFFERSPROC          fgl_DeleteFramebuffers;
extern PFNGLACTIVETEXTUREPROC               fgl_ActiveTexture;
extern PFNGLBINDIMAGETEXTUREPROC            fgl_BindImageTexture;
extern PFNGLDISPATCHCOMPUTEPROC             fgl_DispatchCompute;
extern PFNGLMEMORYBARRIERPROC               fgl_MemoryBarrier;
extern PFNGLGENQUERIESPROC                  fgl_GenQueries;
extern PFNGLDELETEQUERIESPROC               fgl_DeleteQueries;
extern PFNGLBEGINQUERYPROC                  fgl_BeginQuery;
extern PFNGLENDQUERYPROC                    fgl_EndQuery;
extern PFNGLGETQUERYOBJECTUI64VPROC         fgl_GetQueryObjectui64v;
extern PFNGLGETQUERYOBJECTIVPROC            fgl_GetQueryObjectiv;
extern PFNGLGENERATEMIPMAPPROC              fgl_GenerateMipmap;
extern PFNGLTEXSTORAGE2DPROC                fgl_TexStorage2D;

#ifdef __cplusplus
}
#endif

#endif /* FUN_GL_LOADER_H */
