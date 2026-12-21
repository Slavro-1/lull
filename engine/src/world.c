#include "world.h"
#include "png_io.h"
#include "system_info.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

char *fun_read_text_file(const char *path, size_t *out_len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    if (sz < 0) { fclose(f); return NULL; }
    fseek(f, 0, SEEK_SET);
    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return NULL; }
    size_t n = fread(buf, 1, (size_t)sz, f);
    buf[n] = '\0';
    fclose(f);
    if (out_len) *out_len = n;
    return buf;
}

static char *trim_ws(char *s) {
    while (*s && isspace((unsigned char)*s)) s++;
    size_t len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1])) s[--len] = '\0';
    return s;
}

static void unquote_copy(char *dst, size_t cap, const char *src) {
    if (!cap) return;
    while (*src && isspace((unsigned char)*src)) src++;
    size_t len = strlen(src);
    while (len > 0 && isspace((unsigned char)src[len - 1])) len--;
    if (len >= 2 && ((src[0] == '"' && src[len - 1] == '"') || (src[0] == '\'' && src[len - 1] == '\''))) {
        src++;
        len -= 2;
    }
    if (len >= cap) len = cap - 1;
    memcpy(dst, src, len);
    dst[len] = '\0';
}

static bool parse_bool(const char *v) {
    return strcmp(v, "true") == 0 || strcmp(v, "1") == 0 || strcmp(v, "yes") == 0;
}

static FunClockZone parse_clock_zone(const char *s) {
    if (strcmp(s, "top_right") == 0) return FUN_CLOCK_TOP_RIGHT;
    if (strcmp(s, "bottom_left") == 0) return FUN_CLOCK_BOTTOM_LEFT;
    if (strcmp(s, "bottom_right") == 0) return FUN_CLOCK_BOTTOM_RIGHT;
    if (strcmp(s, "center_top") == 0) return FUN_CLOCK_CENTER_TOP;
    if (strcmp(s, "diegetic") == 0) return FUN_CLOCK_DIEGETIC;
    return FUN_CLOCK_TOP_LEFT;
}

static FunPassKind parse_pass_kind(const char *s) {
    if (strcmp(s, "compute_agents") == 0) return FUN_PASS_COMPUTE_AGENTS;
    if (strcmp(s, "compute_image") == 0) return FUN_PASS_COMPUTE_IMAGE;
    return FUN_PASS_FRAG_PINGPONG;
}

static void init_world_defaults(FunWorldMeta *m, const char *id, const char *dir) {
    memset(m, 0, sizeof(*m));
    snprintf(m->id, sizeof(m->id), "%s", id);
    snprintf(m->name, sizeof(m->name), "%s", id);
    snprintf(m->category, sizeof(m->category), "Atmosphere");
    snprintf(m->dir, sizeof(m->dir), "%s", dir);
    snprintf(m->main_shader, sizeof(m->main_shader), "main.frag");
    snprintf(m->clock_style, sizeof(m->clock_style), "editorial");
    m->bloom_intensity = 0.32f;
    m->bloom_threshold = 0.85f;
    m->exposure = 1.0f;
    m->vignette = 0.14f;
    m->grain = 0.008f;
    m->render_scale = 1.0f;
    m->agent_stride = 4;
    m->clock_zone = FUN_CLOCK_TOP_LEFT;
    m->sound_preset = FUN_SOUND_NIGHT;
    m->hidden = (id[0] == '_');
}

static bool parse_world_toml(const char *toml_path, FunWorldMeta *m) {
    char *txt = fun_read_text_file(toml_path, NULL);
    if (!txt) return false;

    enum { SEC_ROOT, SEC_PASS, SEC_PARAM, SEC_PLATES } sec = SEC_ROOT;
    char *saveptr = NULL;
    for (char *line = strtok_r(txt, "\r\n", &saveptr); line; line = strtok_r(NULL, "\r\n", &saveptr)) {
        /* Strip comments outside quotes */
        bool in_q = false;
        for (char *p = line; *p; ++p) {
            if (*p == '"') in_q = !in_q;
            else if (*p == '#' && !in_q) { *p = '\0'; break; }
        }
        char *s = trim_ws(line);
        if (!*s) continue;

        if (s[0] == '[') {
            if (strcmp(s, "[[pass]]") == 0 || strcmp(s, "[[passes]]") == 0) {
                sec = SEC_PASS;
                if (m->pass_count < FUN_MAX_PASSES + FUN_MAX_COMPUTES) {
                    FunPassDesc *pd = &m->passes[m->pass_count++];
                    memset(pd, 0, sizeof(*pd));
                    pd->scale = 1.0f;
                    pd->iterations = 1;
                    pd->target_slot = 0;
                    pd->workgroup_x = 16;
                    pd->workgroup_y = 16;
                }
            } else if (strcmp(s, "[[param]]") == 0 || strcmp(s, "[[params]]") == 0) {
                sec = SEC_PARAM;
                if (m->param_count < FUN_MAX_PARAMS) {
                    FunParamDesc *pr = &m->params[m->param_count++];
                    memset(pr, 0, sizeof(*pr));
                    pr->min_val = 0.0f;
                    pr->max_val = 1.0f;
                    pr->default_val = 0.5f;
                    pr->value = 0.5f;
                }
            } else if (strcmp(s, "[plates]") == 0) {
                sec = SEC_PLATES;
            } else {
                sec = SEC_ROOT;
            }
            continue;
        }

        char *eq = strchr(s, '=');
        if (!eq) continue;
        *eq = '\0';
        char *key = trim_ws(s);
        char *val = trim_ws(eq + 1);
        char strbuf[256];
        unquote_copy(strbuf, sizeof(strbuf), val);

        if (sec == SEC_ROOT) {
            if (strcmp(key, "name") == 0) snprintf(m->name, sizeof(m->name), "%s", strbuf);
            else if (strcmp(key, "subtitle") == 0) snprintf(m->subtitle, sizeof(m->subtitle), "%s", strbuf);
            else if (strcmp(key, "category") == 0) snprintf(m->category, sizeof(m->category), "%s", strbuf);
            else if (strcmp(key, "tags") == 0) snprintf(m->tags, sizeof(m->tags), "%s", strbuf);
            else if (strcmp(key, "main_shader") == 0) snprintf(m->main_shader, sizeof(m->main_shader), "%s", strbuf);
            else if (strcmp(key, "init_compute") == 0) snprintf(m->init_compute, sizeof(m->init_compute), "%s", strbuf);
            else if (strcmp(key, "bloom_intensity") == 0) m->bloom_intensity = (float)atof(strbuf);
            else if (strcmp(key, "bloom_threshold") == 0) m->bloom_threshold = (float)atof(strbuf);
            else if (strcmp(key, "exposure") == 0) m->exposure = (float)atof(strbuf);
            else if (strcmp(key, "vignette") == 0) m->vignette = (float)atof(strbuf);
            else if (strcmp(key, "grain") == 0) m->grain = (float)atof(strbuf);
            else if (strcmp(key, "render_scale") == 0) {
                float rs = (float)atof(strbuf);
                if (rs >= 0.4f && rs <= 1.0f) m->render_scale = rs;
            }
            else if (strcmp(key, "audio_reactive") == 0) m->audio_reactive = parse_bool(strbuf);
            else if (strcmp(key, "solar_reactive") == 0) m->solar_reactive = parse_bool(strbuf);
            else if (strcmp(key, "plasma_compatible") == 0) m->plasma_compatible = parse_bool(strbuf);
            else if (strcmp(key, "hidden") == 0) m->hidden = parse_bool(strbuf);
            else if (strcmp(key, "agent_count") == 0) m->agent_count = atoi(strbuf);
            else if (strcmp(key, "agent_stride") == 0) m->agent_stride = atoi(strbuf);
            else if (strcmp(key, "clock_zone") == 0) m->clock_zone = parse_clock_zone(strbuf);
            else if (strcmp(key, "clock_style") == 0) snprintf(m->clock_style, sizeof(m->clock_style), "%s", strbuf);
            else if (strcmp(key, "sound") == 0 || strcmp(key, "sound_preset") == 0)
                m->sound_preset = fun_audio_preset_from_name(strbuf);
        } else if (sec == SEC_PASS && m->pass_count > 0) {
            FunPassDesc *pd = &m->passes[m->pass_count - 1];
            if (strcmp(key, "kind") == 0) {
                pd->kind = parse_pass_kind(strbuf);
                if (pd->kind == FUN_PASS_COMPUTE_AGENTS) {
                    pd->workgroup_x = 256;
                    pd->workgroup_y = 1;
                }
            } else if (strcmp(key, "shader") == 0) snprintf(pd->shader_file, sizeof(pd->shader_file), "%s", strbuf);
            else if (strcmp(key, "target") == 0 || strcmp(key, "slot") == 0) pd->target_slot = atoi(strbuf);
            else if (strcmp(key, "scale") == 0) pd->scale = (float)atof(strbuf);
            else if (strcmp(key, "iterations") == 0) pd->iterations = atoi(strbuf);
            else if (strcmp(key, "workgroup_x") == 0) pd->workgroup_x = atoi(strbuf);
            else if (strcmp(key, "workgroup_y") == 0) pd->workgroup_y = atoi(strbuf);
        } else if (sec == SEC_PARAM && m->param_count > 0) {
            FunParamDesc *pr = &m->params[m->param_count - 1];
            if (strcmp(key, "name") == 0) snprintf(pr->name, sizeof(pr->name), "%s", strbuf);
            else if (strcmp(key, "label") == 0) snprintf(pr->label, sizeof(pr->label), "%s", strbuf);
            else if (strcmp(key, "min") == 0) pr->min_val = (float)atof(strbuf);
            else if (strcmp(key, "max") == 0) pr->max_val = (float)atof(strbuf);
            else if (strcmp(key, "default") == 0) {
                pr->default_val = (float)atof(strbuf);
                pr->value = pr->default_val;
            }
        } else if (sec == SEC_PLATES) {
            if (strcmp(key, "albedo") == 0) snprintf(m->plate_albedo, sizeof(m->plate_albedo), "%s", strbuf);
            else if (strcmp(key, "normal") == 0) snprintf(m->plate_normal, sizeof(m->plate_normal), "%s", strbuf);
            else if (strcmp(key, "depth") == 0) snprintf(m->plate_depth, sizeof(m->plate_depth), "%s", strbuf);
            else if (strcmp(key, "emissive") == 0) snprintf(m->plate_emissive, sizeof(m->plate_emissive), "%s", strbuf);
        }
    }
    free(txt);
    return true;
}

static int cmp_worlds(const void *a, const void *b) {
    const FunWorldMeta *wa = (const FunWorldMeta *)a;
    const FunWorldMeta *wb = (const FunWorldMeta *)b;
    return strcmp(wa->id, wb->id);
}

static void scan_dir_into(FunWorldCatalog *cat, const char *dir_path, bool include_hidden) {
    DIR *d = opendir(dir_path);
    if (!d) return;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') continue;
        if (cat->count >= FUN_MAX_WORLDS) break;

        char wdir[512], toml[600];
        snprintf(wdir, sizeof(wdir), "%s/%s", dir_path, ent->d_name);
        struct stat st;
        if (stat(wdir, &st) != 0 || !S_ISDIR(st.st_mode)) continue;
        snprintf(toml, sizeof(toml), "%s/world.toml", wdir);
        if (stat(toml, &st) != 0) continue;

        /* Skip duplicates if user plugin overrides same id */
        int existing = fun_world_find(cat, ent->d_name);
        FunWorldMeta meta;
        init_world_defaults(&meta, ent->d_name, wdir);
        if (!parse_world_toml(toml, &meta)) continue;
        if (meta.hidden && !include_hidden) continue;

        if (existing >= 0) {
            cat->items[existing] = meta;
        } else {
            cat->items[cat->count++] = meta;
        }
    }
    closedir(d);
}

int fun_world_scan(FunWorldCatalog *cat, const char *worlds_dir, bool include_hidden) {
    memset(cat, 0, sizeof(*cat));
    if (worlds_dir) snprintf(cat->worlds_dir, sizeof(cat->worlds_dir), "%s", worlds_dir);
    scan_dir_into(cat, worlds_dir, include_hidden);

    /* Also scan user drop-in worlds at ~/.config/lull/worlds/ */
    char cfg[384], user_worlds[512];
    if (fun_sys_config_dir(cfg, sizeof(cfg))) {
        snprintf(user_worlds, sizeof(user_worlds), "%s/worlds", cfg);
        scan_dir_into(cat, user_worlds, include_hidden);
    }

    if (cat->count > 1) {
        qsort(cat->items, (size_t)cat->count, sizeof(FunWorldMeta), cmp_worlds);
    }
    return cat->count;
}

int fun_world_find(const FunWorldCatalog *cat, const char *id) {
    if (!id || !*id) return -1;
    for (int i = 0; i < cat->count; ++i) {
        if (strcmp(cat->items[i].id, id) == 0) return i;
    }
    return -1;
}

GLuint fun_compile_shader_source(GLenum type, const char *src, char *err_buf, size_t err_cap) {
    GLuint sh = fgl_CreateShader(type);
    char *source = src ? strdup(src) : NULL;
    if (!source) { fgl_DeleteShader(sh); return 0; }
    if (!strncmp(source, "#version 460", 12)) {
        char version[8];
        snprintf(version, sizeof version, "%d", fun_gl_caps()->glsl_version);
        memcpy(source + 9, version, 3);
    }
    if (!fun_gl_caps()->has_binding_layout) {
        // Preserve source line numbers and the std140 qualifier.
        for (char *p = source; (p = strstr(p, "layout")); p += 6) {
            char *end = strchr(p, ')'), *binding = strstr(p, "binding");
            if (!end || !binding || binding > end) continue;
            char *comma = strchr(p, ',');
            if (comma && comma < binding) memset(comma, ' ', end - comma);
            else memset(p, ' ', end + 1 - p);
        }
    }
    const char *adjusted = source;
    fgl_ShaderSource(sh, 1, &adjusted, NULL);
    free(source);
    fgl_CompileShader(sh);
    GLint ok = 0;
    fgl_GetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        if (err_buf && err_cap > 0) {
            fgl_GetShaderInfoLog(sh, (GLsizei)err_cap, NULL, err_buf);
            err_buf[err_cap - 1] = '\0';
        }
        fgl_DeleteShader(sh);
        return 0;
    }
    return sh;
}

GLuint fun_link_vf_program(GLuint vert, GLuint frag, char *err_buf, size_t err_cap) {
    GLuint prog = fgl_CreateProgram();
    fgl_AttachShader(prog, vert);
    fgl_AttachShader(prog, frag);
    fgl_LinkProgram(prog);
    GLint ok = 0;
    fgl_GetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        if (err_buf && err_cap > 0) {
            fgl_GetProgramInfoLog(prog, (GLsizei)err_cap, NULL, err_buf);
            err_buf[err_cap - 1] = '\0';
        }
        fgl_DeleteProgram(prog);
        return 0;
    }
    if (!fun_gl_caps()->has_binding_layout) {
        GLint saved;
        glGetIntegerv(GL_CURRENT_PROGRAM, &saved);
        fgl_UseProgram(prog);
        GLuint block = fgl_GetUniformBlockIndex(prog, "FunGlobals");
        if (block != GL_INVALID_INDEX) fgl_UniformBlockBinding(prog, block, 0);
        const char *units[] = {"u_Pass0","u_Pass1","u_Pass2","u_Pass3","u_AudioFFT","u_BlueNoise",
            "u_PlateAlbedo","u_PlateNormal","u_PlateDepth","u_PlateEmissive","u_AlbumArt",NULL};
        for (int i = 0; units[i]; ++i) fgl_Uniform1i(fgl_GetUniformLocation(prog, units[i]), i);
        // Single-source shaders default to unit zero. Composite and glass share u_BlueNoise.
        if (fgl_GetUniformLocation(prog, "u_Scene") >= 0) {
            fgl_Uniform1i(fgl_GetUniformLocation(prog, "u_Bloom"), 1);
            fgl_Uniform1i(fgl_GetUniformLocation(prog, "u_PrevScene"), 2);
            fgl_Uniform1i(fgl_GetUniformLocation(prog, "u_BlueNoise"), 3);
            fgl_Uniform1i(fgl_GetUniformLocation(prog, "u_PrevBlur"), 4);
        } else if (fgl_GetUniformLocation(prog, "u_BlurTex") >= 0)
            fgl_Uniform1i(fgl_GetUniformLocation(prog, "u_BlueNoise"), 1);
        fgl_UseProgram(saved);
    }
    return prog;
}

GLuint fun_link_compute_program(GLuint comp, char *err_buf, size_t err_cap) {
    GLuint prog = fgl_CreateProgram();
    fgl_AttachShader(prog, comp);
    fgl_LinkProgram(prog);
    GLint ok = 0;
    fgl_GetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        if (err_buf && err_cap > 0) {
            fgl_GetProgramInfoLog(prog, (GLsizei)err_cap, NULL, err_buf);
            err_buf[err_cap - 1] = '\0';
        }
        fgl_DeleteProgram(prog);
        return 0;
    }
    return prog;
}

static char *assemble_world_shader(const char *common_src, const char *body_src, bool is_compute) {
    /* The active context determines the version for both the prelude and the body. */
    const char *body = body_src;
    while (*body && (*body == ' ' || *body == '\t' || *body == '\r' || *body == '\n')) body++;
    if (strncmp(body, "#version", 8) == 0) {
        const char *nl = strchr(body, '\n');
        body = nl ? (nl + 1) : body;
    }
    char hdr[96];
    snprintf(hdr, sizeof hdr, "#version %d core\n%s", fun_gl_caps()->glsl_version,
             is_compute ? "" : "in vec2 v_UV;\nout vec4 FragColor;\n");
    size_t len = strlen(hdr) + strlen(common_src) + strlen(body) + 64;
    char *out = (char *)malloc(len);
    if (!out) return NULL;
    snprintf(out, len, "%s\n%s\n#line 1\n%s\n", hdr, common_src, body);
    return out;
}

static GLuint load_plate_texture(const FunWorldMeta *meta, const char *filename, bool srgb) {
    if (!filename || !*filename) return 0;
    char path[700];
    char cache[384];
    struct stat st;

    /* Check cached 4K->1080p plates first (~/.cache/lull/plates/<id>/<file>), fallback to world dir */
    if (fun_sys_cache_dir(cache, sizeof(cache))) {
        snprintf(path, sizeof(path), "%s/plates/%s/%s", cache, meta->id, filename);
        if (stat(path, &st) != 0) {
            snprintf(path, sizeof(path), "%s/%s", meta->dir, filename);
        }
    } else {
        snprintf(path, sizeof(path), "%s/%s", meta->dir, filename);
    }
    if (stat(path, &st) != 0) return 0;

    FunImageRGBA img;
    if (!fun_png_load_rgba(path, &img, false)) return 0;

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8,
                 img.width, img.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, img.pixels);
    fgl_GenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);
    fun_image_free(&img);
    return tex;
}

static uint64_t compute_world_mtime(const FunWorldMeta *meta) {
    uint64_t best = 0;
    DIR *d = opendir(meta->dir);
    if (!d) return 0;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') continue;
        char p[700];
        snprintf(p, sizeof(p), "%s/%s", meta->dir, ent->d_name);
        struct stat st;
        if (stat(p, &st) == 0 && S_ISREG(st.st_mode)) {
            uint64_t t = (uint64_t)st.st_mtim.tv_sec * 1000000000ULL + (uint64_t)st.st_mtim.tv_nsec;
            if (t > best) best = t;
        }
    }
    closedir(d);
    return best;
}

bool fun_world_check_hot_reload(const FunWorldMeta *meta, uint64_t last_mtime, uint64_t *out_mtime) {
    uint64_t now = compute_world_mtime(meta);
    if (out_mtime) *out_mtime = now;
    return (now != 0 && now != last_mtime);
}

bool fun_world_gpu_load(FunWorldGPU *gpu, const FunWorldMeta *meta, int world_index,
                        const char *shaders_dir, GLuint fullscreen_vert) {
    bool compute = meta->init_compute[0] || meta->agent_count > 0;
    for (int i = 0; i < meta->pass_count; ++i)
        compute |= meta->passes[i].kind != FUN_PASS_FRAG_PINGPONG;
    const FunGLCaps *caps = fun_gl_caps();
    if (compute && !caps->has_compute) {
        snprintf(gpu->last_error, sizeof gpu->last_error,
                 "World '%s' requires OpenGL 4.3+ compute shaders (detected OpenGL %d.%d)",
                 meta->id, caps->major, caps->minor);
        return false;
    }
    FunWorldGPU tmp;
    memset(&tmp, 0, sizeof(tmp));
    tmp.world_index = world_index;
    tmp.pass_count = meta->pass_count;

    char common_path[640];
    snprintf(common_path, sizeof(common_path), "%s/common.glsl", shaders_dir);
    char *common_src = fun_read_text_file(common_path, NULL);
    if (!common_src) {
        snprintf(gpu->last_error, sizeof(gpu->last_error), "Missing %s", common_path);
        return false;
    }

    /* 1. Optional one-shot init compute shader */
    if (meta->init_compute[0]) {
        char p[640];
        snprintf(p, sizeof(p), "%s/%s", meta->dir, meta->init_compute);
        char *body = fun_read_text_file(p, NULL);
        if (!body) {
            snprintf(gpu->last_error, sizeof(gpu->last_error), "Cannot read %s", p);
            free(common_src);
            return false;
        }
        char *src = assemble_world_shader(common_src, body, true);
        free(body);
        char err[768] = {0};
        GLuint sh = fun_compile_shader_source(GL_COMPUTE_SHADER, src, err, sizeof(err));
        free(src);
        if (!sh) {
            snprintf(gpu->last_error, sizeof(gpu->last_error), "%s: %s", meta->init_compute, err);
            free(common_src);
            fun_world_gpu_destroy(&tmp);
            return false;
        }
        tmp.init_prog = fun_link_compute_program(sh, err, sizeof(err));
        fgl_DeleteShader(sh);
        if (!tmp.init_prog) {
            snprintf(gpu->last_error, sizeof(gpu->last_error), "%s link: %s", meta->init_compute, err);
            free(common_src);
            fun_world_gpu_destroy(&tmp);
            return false;
        }
    }

    /* 2. Ordered simulation passes (compute or ping-pong fragment) */
    for (int i = 0; i < meta->pass_count; ++i) {
        const FunPassDesc *pd = &meta->passes[i];
        char p[640];
        snprintf(p, sizeof(p), "%s/%s", meta->dir, pd->shader_file);
        char *body = fun_read_text_file(p, NULL);
        if (!body) {
            snprintf(gpu->last_error, sizeof(gpu->last_error), "Cannot read pass %s", p);
            free(common_src);
            fun_world_gpu_destroy(&tmp);
            return false;
        }
        bool is_comp = (pd->kind != FUN_PASS_FRAG_PINGPONG);
        char *src = assemble_world_shader(common_src, body, is_comp);
        free(body);
        char err[768] = {0};
        GLuint sh = fun_compile_shader_source(is_comp ? GL_COMPUTE_SHADER : GL_FRAGMENT_SHADER,
                                              src, err, sizeof(err));
        free(src);
        if (!sh) {
            snprintf(gpu->last_error, sizeof(gpu->last_error), "%s: %s", pd->shader_file, err);
            free(common_src);
            fun_world_gpu_destroy(&tmp);
            return false;
        }
        tmp.pass_progs[i] = is_comp
            ? fun_link_compute_program(sh, err, sizeof(err))
            : fun_link_vf_program(fullscreen_vert, sh, err, sizeof(err));
        fgl_DeleteShader(sh);
        if (!tmp.pass_progs[i]) {
            snprintf(gpu->last_error, sizeof(gpu->last_error), "%s link: %s", pd->shader_file, err);
            free(common_src);
            fun_world_gpu_destroy(&tmp);
            return false;
        }
    }

    /* 3. Main HDR fragment shader */
    {
        char p[640];
        snprintf(p, sizeof(p), "%s/%s", meta->dir, meta->main_shader);
        char *body = fun_read_text_file(p, NULL);
        if (!body) {
            snprintf(gpu->last_error, sizeof(gpu->last_error), "Cannot read %s", p);
            free(common_src);
            fun_world_gpu_destroy(&tmp);
            return false;
        }
        char *src = assemble_world_shader(common_src, body, false);
        free(body);
        char err[768] = {0};
        GLuint sh = fun_compile_shader_source(GL_FRAGMENT_SHADER, src, err, sizeof(err));
        free(src);
        if (!sh) {
            snprintf(gpu->last_error, sizeof(gpu->last_error), "%s: %s", meta->main_shader, err);
            free(common_src);
            fun_world_gpu_destroy(&tmp);
            return false;
        }
        tmp.main_prog = fun_link_vf_program(fullscreen_vert, sh, err, sizeof(err));
        fgl_DeleteShader(sh);
        if (!tmp.main_prog) {
            snprintf(gpu->last_error, sizeof(gpu->last_error), "%s link: %s", meta->main_shader, err);
            free(common_src);
            fun_world_gpu_destroy(&tmp);
            return false;
        }
    }
    free(common_src);

    /* 4. Allocate persistent SSBO if world uses GPU compute agents */
    if (meta->agent_count > 0) {
        int stride = meta->agent_stride > 0 ? meta->agent_stride : 4;
        tmp.agent_count = meta->agent_count;
        if (caps->gpu_tier != FUN_GPU_DISCRETE) {
            int divisor = caps->gpu_tier == FUN_GPU_SOFTWARE ? 8 : 2;
            tmp.agent_count = ((tmp.agent_count / divisor + 255) / 256) * 256;
            if (divisor == 8 && tmp.agent_count < 16384) tmp.agent_count = 16384;
        }
        tmp.agent_stride = stride;
        tmp.ssbo_bytes = (size_t)tmp.agent_count * (size_t)stride * sizeof(float);
        fgl_GenBuffers(1, &tmp.ssbo);
        fgl_BindBuffer(GL_SHADER_STORAGE_BUFFER, tmp.ssbo);
        fgl_BufferData(GL_SHADER_STORAGE_BUFFER, (GLsizeiptr)tmp.ssbo_bytes, NULL, GL_DYNAMIC_COPY);
        fgl_BindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
        tmp.needs_init = true;
    }

    /* 5. Optional 2.5D PBR plates */
    tmp.plate_albedo   = load_plate_texture(meta, meta->plate_albedo, true);
    tmp.plate_normal   = load_plate_texture(meta, meta->plate_normal, false);
    tmp.plate_depth    = load_plate_texture(meta, meta->plate_depth, false);
    tmp.plate_emissive = load_plate_texture(meta, meta->plate_emissive, true);
    tmp.latest_mtime   = compute_world_mtime(meta);

    /* Swap cleanly */
    fun_world_gpu_destroy(gpu);
    *gpu = tmp;
    gpu->last_error[0] = '\0';
    return true;
}

void fun_world_gpu_destroy(FunWorldGPU *gpu) {
    if (!gpu) return;
    if (gpu->main_prog) fgl_DeleteProgram(gpu->main_prog);
    if (gpu->init_prog) fgl_DeleteProgram(gpu->init_prog);
    for (int i = 0; i < FUN_MAX_PASSES + FUN_MAX_COMPUTES; ++i) {
        if (gpu->pass_progs[i]) fgl_DeleteProgram(gpu->pass_progs[i]);
    }
    if (gpu->ssbo) fgl_DeleteBuffers(1, &gpu->ssbo);
    GLuint plates[4] = { gpu->plate_albedo, gpu->plate_normal, gpu->plate_depth, gpu->plate_emissive };
    for (int i = 0; i < 4; ++i) {
        if (plates[i]) glDeleteTextures(1, &plates[i]);
    }
    memset(gpu, 0, sizeof(*gpu));
    gpu->world_index = -1;
}
