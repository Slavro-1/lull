#include "gl_loader.h"
#include <stdio.h>
#include <string.h>

PFNGLGENVERTEXARRAYSPROC             fgl_GenVertexArrays = NULL;
PFNGLBINDVERTEXARRAYPROC             fgl_BindVertexArray = NULL;
PFNGLDELETEVERTEXARRAYSPROC          fgl_DeleteVertexArrays = NULL;
PFNGLGENBUFFERSPROC                  fgl_GenBuffers = NULL;
PFNGLBINDBUFFERPROC                  fgl_BindBuffer = NULL;
PFNGLBINDBUFFERBASEPROC              fgl_BindBufferBase = NULL;
PFNGLBUFFERDATAPROC                  fgl_BufferData = NULL;
PFNGLBUFFERSUBDATAPROC               fgl_BufferSubData = NULL;
PFNGLDELETEBUFFERSPROC               fgl_DeleteBuffers = NULL;
PFNGLCREATESHADERPROC                fgl_CreateShader = NULL;
PFNGLSHADERSOURCEPROC                fgl_ShaderSource = NULL;
PFNGLCOMPILESHADERPROC               fgl_CompileShader = NULL;
PFNGLGETSHADERIVPROC                 fgl_GetShaderiv = NULL;
PFNGLGETSHADERINFOLOGPROC            fgl_GetShaderInfoLog = NULL;
PFNGLDELETESHADERPROC                fgl_DeleteShader = NULL;
PFNGLCREATEPROGRAMPROC               fgl_CreateProgram = NULL;
PFNGLATTACHSHADERPROC                fgl_AttachShader = NULL;
PFNGLLINKPROGRAMPROC                 fgl_LinkProgram = NULL;
PFNGLGETPROGRAMIVPROC                fgl_GetProgramiv = NULL;
PFNGLGETPROGRAMINFOLOGPROC           fgl_GetProgramInfoLog = NULL;
PFNGLUSEPROGRAMPROC                  fgl_UseProgram = NULL;
PFNGLDELETEPROGRAMPROC               fgl_DeleteProgram = NULL;
PFNGLGETUNIFORMLOCATIONPROC          fgl_GetUniformLocation = NULL;
PFNGLUNIFORM1IPROC                   fgl_Uniform1i = NULL;
PFNGLUNIFORM1FPROC                   fgl_Uniform1f = NULL;
PFNGLUNIFORM2FPROC                   fgl_Uniform2f = NULL;
PFNGLUNIFORM4FPROC                   fgl_Uniform4f = NULL;
PFNGLGENFRAMEBUFFERSPROC             fgl_GenFramebuffers = NULL;
PFNGLBINDFRAMEBUFFERPROC             fgl_BindFramebuffer = NULL;
PFNGLFRAMEBUFFERTEXTURE2DPROC        fgl_FramebufferTexture2D = NULL;
PFNGLCHECKFRAMEBUFFERSTATUSPROC      fgl_CheckFramebufferStatus = NULL;
PFNGLDELETEFRAMEBUFFERSPROC          fgl_DeleteFramebuffers = NULL;
PFNGLACTIVETEXTUREPROC               fgl_ActiveTexture = NULL;
PFNGLBINDIMAGETEXTUREPROC            fgl_BindImageTexture = NULL;
PFNGLDISPATCHCOMPUTEPROC             fgl_DispatchCompute = NULL;
PFNGLMEMORYBARRIERPROC               fgl_MemoryBarrier = NULL;
PFNGLGENQUERIESPROC                  fgl_GenQueries = NULL;
PFNGLDELETEQUERIESPROC               fgl_DeleteQueries = NULL;
PFNGLBEGINQUERYPROC                  fgl_BeginQuery = NULL;
PFNGLENDQUERYPROC                    fgl_EndQuery = NULL;
PFNGLGETQUERYOBJECTUI64VPROC         fgl_GetQueryObjectui64v = NULL;
PFNGLGETQUERYOBJECTIVPROC            fgl_GetQueryObjectiv = NULL;
PFNGLGENERATEMIPMAPPROC              fgl_GenerateMipmap = NULL;
PFNGLTEXSTORAGE2DPROC                fgl_TexStorage2D = NULL;

#define LOAD_GL(fn) do { \
    void *sym_ = loader("gl" #fn); \
    if (!sym_) { \
        fprintf(stderr, "lull-stage: missing OpenGL 4.6 symbol gl%s\n", #fn); \
        return false; \
    } \
    memcpy(&fgl_##fn, &sym_, sizeof(sym_)); \
} while (0)

bool fun_gl_load(FunGLProcFn loader) {
    if (!loader) return false;
    LOAD_GL(GenVertexArrays);
    LOAD_GL(BindVertexArray);
    LOAD_GL(DeleteVertexArrays);
    LOAD_GL(GenBuffers);
    LOAD_GL(BindBuffer);
    LOAD_GL(BindBufferBase);
    LOAD_GL(BufferData);
    LOAD_GL(BufferSubData);
    LOAD_GL(DeleteBuffers);
    LOAD_GL(CreateShader);
    LOAD_GL(ShaderSource);
    LOAD_GL(CompileShader);
    LOAD_GL(GetShaderiv);
    LOAD_GL(GetShaderInfoLog);
    LOAD_GL(DeleteShader);
    LOAD_GL(CreateProgram);
    LOAD_GL(AttachShader);
    LOAD_GL(LinkProgram);
    LOAD_GL(GetProgramiv);
    LOAD_GL(GetProgramInfoLog);
    LOAD_GL(UseProgram);
    LOAD_GL(DeleteProgram);
    LOAD_GL(GetUniformLocation);
    LOAD_GL(Uniform1i);
    LOAD_GL(Uniform1f);
    LOAD_GL(Uniform2f);
    LOAD_GL(Uniform4f);
    LOAD_GL(GenFramebuffers);
    LOAD_GL(BindFramebuffer);
    LOAD_GL(FramebufferTexture2D);
    LOAD_GL(CheckFramebufferStatus);
    LOAD_GL(DeleteFramebuffers);
    LOAD_GL(ActiveTexture);
    LOAD_GL(BindImageTexture);
    LOAD_GL(DispatchCompute);
    LOAD_GL(MemoryBarrier);
    LOAD_GL(GenQueries);
    LOAD_GL(DeleteQueries);
    LOAD_GL(BeginQuery);
    LOAD_GL(EndQuery);
    LOAD_GL(GetQueryObjectui64v);
    LOAD_GL(GetQueryObjectiv);
    LOAD_GL(GenerateMipmap);
    LOAD_GL(TexStorage2D);
    return true;
}
