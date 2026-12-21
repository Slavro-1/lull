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

#include <stdlib.h>
#include <ctype.h>
PFNGLBLITFRAMEBUFFERPROC fgl_BlitFramebuffer;
PFNGLUNIFORMBLOCKBINDINGPROC fgl_UniformBlockBinding;
PFNGLGETUNIFORMBLOCKINDEXPROC fgl_GetUniformBlockIndex;
static FunGLCaps caps;

const FunGLCaps *fun_gl_caps(void) { return &caps; }

const char *fun_gpu_tier_name(FunGpuTier tier) {
    return tier == FUN_GPU_SOFTWARE ? "software" :
           tier == FUN_GPU_INTEGRATED ? "integrated" : "discrete";
}

FunGpuTier fun_gpu_classify(const char *renderer, const char *vendor) {
    const char *force = getenv("LULL_GPU_TIER");
    for (int i = 0; force && i <= FUN_GPU_SOFTWARE; ++i)
        if (!strcmp(force, fun_gpu_tier_name(i))) return i;
    char name[320];
    snprintf(name, sizeof name, "%s %s", renderer, vendor);
    for (char *c = name; *c; c++) *c = (char)tolower((unsigned char)*c);
    const char *soft[] = {"llvmpipe","softpipe","swrast","lavapipe","swiftshader","basic render",NULL};
    for (int i = 0; soft[i]; ++i) if (strstr(name, soft[i])) return FUN_GPU_SOFTWARE;
    if (strstr(name,"rx ") || strstr(name,"pro ") || strstr(name,"vega 56") ||
        strstr(name,"vega 64") || strstr(name,"arc a") || strstr(name,"arc b") ||
        strstr(name,"arc(tm) a") || strstr(name,"arc(tm) b") || strstr(name,"nvidia"))
        return FUN_GPU_DISCRETE;
    const char *integrated[] = {"intel","iris","uhd graphics","hd graphics","radeon graphics",
        "renoir","cezanne","barcelo","rembrandt","phoenix","hawk point","strix","vangogh",
        "v3d","vc4","panfrost","freedreno","mali","adreno","apple","svga3d","virgl",NULL};
    for (int i = 0; integrated[i]; ++i) if (strstr(name, integrated[i])) return FUN_GPU_INTEGRATED;
    return FUN_GPU_DISCRETE;
}

#define OPTIONAL(fn) do { void *sym = loader("gl" #fn); memcpy(&fgl_##fn, &sym, sizeof sym); } while (0)
#define LOAD_GL(fn) do { \
    void *sym_ = loader("gl" #fn); \
    if (!sym_) { \
        fprintf(stderr, "lull-stage: missing OpenGL symbol gl%s\n", #fn); \
        return false; \
    } \
    memcpy(&fgl_##fn, &sym_, sizeof(sym_)); \
} while (0)

bool fun_gl_load(FunGLProcFn loader) {
    caps = (FunGLCaps){0};
    if (!loader || !glGetString(GL_VERSION)) return false;
    glGetIntegerv(GL_MAJOR_VERSION, &caps.major);
    glGetIntegerv(GL_MINOR_VERSION, &caps.minor);
    int v = caps.major * 10 + caps.minor;
    if (v < 33) return false;
    snprintf(caps.renderer, sizeof caps.renderer, "%s", glGetString(GL_RENDERER));
    snprintf(caps.vendor, sizeof caps.vendor, "%s", glGetString(GL_VENDOR));
    snprintf(caps.version, sizeof caps.version, "%s", glGetString(GL_VERSION));
    caps.gpu_tier = fun_gpu_classify(caps.renderer, caps.vendor);
    caps.glsl_version = v >= 46 ? 460 : v >= 45 ? 450 : v >= 43 ? 430 : v >= 42 ? 420 : 330;
    caps.has_binding_layout = v >= 42;
    LOAD_GL(UniformBlockBinding);
    LOAD_GL(GetUniformBlockIndex);
    LOAD_GL(BlitFramebuffer);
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
    OPTIONAL(BindImageTexture);
    OPTIONAL(DispatchCompute);
    OPTIONAL(MemoryBarrier);
    OPTIONAL(GenQueries);
    OPTIONAL(DeleteQueries);
    OPTIONAL(BeginQuery);
    OPTIONAL(EndQuery);
    OPTIONAL(GetQueryObjectui64v);
    OPTIONAL(GetQueryObjectiv);
    LOAD_GL(GenerateMipmap);
    OPTIONAL(TexStorage2D);
    caps.has_compute = v >= 43 && fgl_DispatchCompute && fgl_BindImageTexture && fgl_MemoryBarrier;
    caps.has_tex_storage = v >= 42 && fgl_TexStorage2D;
    /* Crocus on Sandy Bridge can abort when polling a completed timer query.
       GPU timing is optional. Keep the hardware context and skip its queries. */
    bool sandy_bridge_mesa = strstr(caps.version, "Mesa") &&
        (strstr(caps.renderer, "(SNB ") || strstr(caps.renderer, "Sandybridge"));
    caps.has_timer_query = !sandy_bridge_mesa && fgl_GenQueries && fgl_DeleteQueries &&
        fgl_BeginQuery && fgl_EndQuery && fgl_GetQueryObjectui64v && fgl_GetQueryObjectiv;
    return true;
}

void fun_gl_tex_storage_2d(GLenum target, GLenum fmt, GLsizei w, GLsizei h) {
    if (caps.has_tex_storage) fgl_TexStorage2D(target, 1, fmt, w, h);
    else glTexImage2D(target, 0, fmt, w, h, 0, GL_RGBA,
                      fmt == GL_RGBA16F ? GL_HALF_FLOAT : GL_UNSIGNED_BYTE, NULL);
}

void fun_gl_blit_fbo(GLuint src, GLuint dst, GLint x, GLint y, GLint x1, GLint y1,
                     GLint dx, GLint dy, GLint dx1, GLint dy1, GLenum filter) {
    GLint read, draw;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
    fgl_BindFramebuffer(GL_READ_FRAMEBUFFER, src);
    fgl_BindFramebuffer(GL_DRAW_FRAMEBUFFER, dst);
    fgl_BlitFramebuffer(x,y,x1,y1,dx,dy,dx1,dy1,GL_COLOR_BUFFER_BIT,filter);
    fgl_BindFramebuffer(GL_READ_FRAMEBUFFER, read);
    fgl_BindFramebuffer(GL_DRAW_FRAMEBUFFER, draw);
}

void fun_gl_blit_fbo_cover(GLuint src, int w, int h, GLuint dst, int dw, int dh) {
    if (w <= 0 || h <= 0 || dw <= 0 || dh <= 0) return;
    int cw = w, ch = h;
    if ((double)w * dh > (double)h * dw) cw = (int)((double)h * dw / dh + .5);
    else ch = (int)((double)w * dh / dw + .5);
    if (!cw) cw = 1;
    if (!ch) ch = 1;
    int x = (w - cw)/2, y = (h - ch)/2;
    fun_gl_blit_fbo(src, dst, x, y, x+cw, y+ch, 0, 0, dw, dh, GL_LINEAR);
}
