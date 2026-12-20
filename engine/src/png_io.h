#ifndef FUN_PNG_IO_H
#define FUN_PNG_IO_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct FunImageRGBA {
    int width;
    int height;
    uint8_t *pixels; /* tight RGBA8 row-major, top-to-bottom (caller frees via fun_image_free) */
} FunImageRGBA;

/* Load any PNG via Cairo into tight RGBA8 (un-premultiplied or premultiplied option). */
bool fun_png_load_rgba(const char *path, FunImageRGBA *out, bool premultiply);
void fun_image_free(FunImageRGBA *img);

/* Write tight RGBA8 buffer (flip_y=true for OpenGL glReadPixels bottom-to-top buffers) to PNG. */
bool fun_png_write_rgba(const char *path, int width, int height, const uint8_t *rgba, bool flip_y);

/* Optional raw RGBA -> ffmpeg MP4 pipe writer for headless 1080p60 GPU video export. */
typedef struct FunVideoPipe FunVideoPipe;
FunVideoPipe *fun_video_pipe_open(const char *out_path, int width, int height, int fps);
bool fun_video_pipe_write_frame(FunVideoPipe *vp, const uint8_t *rgba_bottom_up);
bool fun_video_pipe_close(FunVideoPipe *vp);

#ifdef __cplusplus
}
#endif

#endif /* FUN_PNG_IO_H */
