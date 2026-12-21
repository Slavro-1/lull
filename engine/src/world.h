#ifndef FUN_WORLD_H
#define FUN_WORLD_H

#include <stdbool.h>
#include <stdint.h>
#include "gl_loader.h"
#include "audio.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FUN_MAX_WORLDS       64
#define FUN_MAX_PASSES       4
#define FUN_MAX_COMPUTES     4
#define FUN_MAX_PARAMS       8

typedef enum FunPassKind {
    FUN_PASS_FRAG_PINGPONG = 0,  /* Fragment pass writing into RGBA16F ping-pong FBO */
    FUN_PASS_COMPUTE_AGENTS,     /* Compute pass operating on SSBO + image2D (1D dispatch over agent_count) */
    FUN_PASS_COMPUTE_IMAGE       /* Compute pass operating on 2D image grid (ceil(W/16) x ceil(H/16)) */
} FunPassKind;

typedef struct FunPassDesc {
    FunPassKind kind;
    char        shader_file[128]; /* relative to world dir */
    int         target_slot;      /* 0..3 ping-pong FBO slot (or -1 for SSBO-only) */
    float       scale;            /* resolution scale e.g. 1.0, 0.5, 0.25 */
    int         iterations;       /* sub-steps per frame (e.g. Jacobi pressure solver = 12) */
    int         workgroup_x;      /* compute workgroup size X (default 256 for agents, 16 for image) */
    int         workgroup_y;      /* compute workgroup size Y (default 1 for agents, 16 for image) */
} FunPassDesc;

typedef struct FunParamDesc {
    char  name[48];
    char  label[64];
    float min_val;
    float max_val;
    float default_val;
    float value;
} FunParamDesc;

typedef enum FunClockZone {
    FUN_CLOCK_TOP_LEFT = 0,
    FUN_CLOCK_TOP_RIGHT,
    FUN_CLOCK_BOTTOM_LEFT,
    FUN_CLOCK_BOTTOM_RIGHT,
    FUN_CLOCK_CENTER_TOP,
    FUN_CLOCK_DIEGETIC /* world draws its own built-in clock; hide HUD clock by default */
} FunClockZone;

typedef struct FunWorldMeta {
    char id[64];
    char name[96];
    char subtitle[160];
    char category[64];      /* "Living Sim", "Atmosphere", "2.5D Diorama", "Horology & Space", "Astra Original" */
    char tags[160];         /* comma-separated mood tags */
    char dir[512];          /* absolute world directory */
    char main_shader[128];  /* default "main.frag" */

    /* Pipeline parameters */
    float bloom_intensity;  /* default 0.35 */
    float bloom_threshold;  /* default 0.85 */
    float exposure;         /* default 1.0 */
    float vignette;         /* default 0.14 */
    float grain;            /* default 0.008 */
    float render_scale;     /* default 1.0 (heavy 3D raymarchers can set 0.85 if needed) */
    bool  audio_reactive;
    bool  solar_reactive;
    bool  plasma_compatible;
    bool  favorite;
    bool  hidden;           /* e.g. _calibration */

    /* Compute SSBO config */
    int   agent_count;      /* e.g. 1500000 for Physarum, 500000 for Chladni */
    int   agent_stride;     /* floats per agent (default 4 = vec4) */
    char  init_compute[128];/* optional one-shot init compute shader run on world load/reset */

    /* Ordered simulation passes run before main.frag */
    int          pass_count;
    FunPassDesc  passes[FUN_MAX_PASSES + FUN_MAX_COMPUTES];

    /* Optional 2.5D PBR plates (loaded from ~/.cache/lull/plates/<id>/ or world dir) */
    char plate_albedo[128];
    char plate_normal[128];
    char plate_depth[128];
    char plate_emissive[128];

    /* Clock & Audio defaults */
    FunClockZone   clock_zone;
    char           clock_style[32];  /* "editorial", "modern", "mono", "minimal" */
    FunSoundPreset sound_preset;

    /* Custom studio tuner sliders */
    int          param_count;
    FunParamDesc params[FUN_MAX_PARAMS];

    /* Runtime preview thumbnail texture (loaded lazily or captured) */
    GLuint thumb_tex;
    int    thumb_w;
    int    thumb_h;
} FunWorldMeta;

typedef struct FunWorldCatalog {
    FunWorldMeta items[FUN_MAX_WORLDS];
    int          count;
    char         worlds_dir[512];
} FunWorldCatalog;

/* Compiled GPU resources for one active world. */
typedef struct FunWorldGPU {
    int    world_index;
    GLuint main_prog;
    GLuint init_prog;
    GLuint pass_progs[FUN_MAX_PASSES + FUN_MAX_COMPUTES];
    int    pass_count;

    GLuint ssbo;
    size_t ssbo_bytes;
    int    agent_count;
    int    agent_stride;
    bool   needs_init;

    /* Optional 2.5D PBR plate textures */
    GLuint plate_albedo;
    GLuint plate_normal;
    GLuint plate_depth;
    GLuint plate_emissive;

    /* Hot-reload tracking */
    uint64_t latest_mtime;
    char     last_error[1024];
} FunWorldGPU;

/* Scan worlds_dir for subdirs containing world.toml (sorted deterministically; hidden skipped unless include_hidden). */
int fun_world_scan(FunWorldCatalog *cat, const char *worlds_dir, bool include_hidden);
int fun_world_find(const FunWorldCatalog *cat, const char *id);

/* Compile & load a world onto the current GL 3.3+ context. Keeps previous error in gpu->last_error on failure. */
bool fun_world_gpu_load(FunWorldGPU *gpu, const FunWorldMeta *meta, int world_index,
                        const char *shaders_dir, GLuint fullscreen_vert);
void fun_world_gpu_destroy(FunWorldGPU *gpu);

/* Check if any shader or world.toml in meta->dir changed on disk since last load. */
bool fun_world_check_hot_reload(const FunWorldMeta *meta, uint64_t last_mtime, uint64_t *out_mtime);

/* Utility: compile standalone shader / program from file or source string. */
GLuint fun_compile_shader_source(GLenum type, const char *src, char *err_buf, size_t err_cap);
GLuint fun_link_vf_program(GLuint vert, GLuint frag, char *err_buf, size_t err_cap);
GLuint fun_link_compute_program(GLuint comp, char *err_buf, size_t err_cap);
char  *fun_read_text_file(const char *path, size_t *out_len);

#ifdef __cplusplus
}
#endif

#endif /* FUN_WORLD_H */
