#define _GNU_SOURCE
#include "png_io.h"

#include <cairo/cairo.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static size_t frame_size(int w, int h)
{
    if (w <= 0 || h <= 0 || SIZE_MAX / 4 / (unsigned)w < (unsigned)h)
        return 0;
    return (size_t)w * h * 4;
}

void fun_image_free(FunImageRGBA *img)
{
    if (img) {
        free(img->pixels);
        *img = (FunImageRGBA){0};
    }
}

static unsigned straight(unsigned value, unsigned alpha)
{
    if (!alpha) return 0;
    unsigned v = (value * 255 + alpha / 2) / alpha;
    return v > 255 ? 255 : v;
}

bool fun_png_load_rgba(const char *path, FunImageRGBA *out, bool premultiply)
{
    if (!out) return false;
    *out = (FunImageRGBA){0};
    if (!path) return false;
    cairo_surface_t *src = cairo_image_surface_create_from_png(path);
    if (cairo_surface_status(src) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(src);
        return false;
    }
    int w = cairo_image_surface_get_width(src), h = cairo_image_surface_get_height(src);
    /* Painting also expands opaque RGB24 and grayscale formats to native ARGB32. */
    cairo_surface_t *argb = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    cairo_t *cr = cairo_create(argb);
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_set_source_surface(cr, src, 0, 0);
    cairo_paint(cr);
    size_t size = frame_size(w, h);
    unsigned char *rgba = size && cairo_status(cr) == CAIRO_STATUS_SUCCESS ? malloc(size) : NULL;
    cairo_destroy(cr);
    cairo_surface_destroy(src);
    if (rgba) {
        cairo_surface_flush(argb);
        const unsigned char *data = cairo_image_surface_get_data(argb);
        int stride = cairo_image_surface_get_stride(argb);
        unsigned char *dst = rgba;
        for (int y = 0; y < h; ++y) {
            const uint32_t *row = (const uint32_t *)(data + (size_t)y * stride);
            for (int x = 0; x < w; ++x) {
                uint32_t p = row[x];
                unsigned a = p >> 24;
                for (int shift = 16; shift >= 0; shift -= 8) {
                    unsigned c = (p >> shift) & 255;
                    *dst++ = premultiply ? c : straight(c, a);
                }
                *dst++ = a;
            }
        }
        *out = (FunImageRGBA){w, h, rgba};
    }
    cairo_surface_destroy(argb);
    return rgba != NULL;
}

bool fun_png_write_rgba(const char *path, int w, int h, const uint8_t *rgba, bool flip_y)
{
    int stride = cairo_format_stride_for_width(CAIRO_FORMAT_ARGB32, w);
    if (!path || !rgba || !frame_size(w, h) || stride <= 0 ||
        (size_t)h > SIZE_MAX / (unsigned)stride) return false;
    unsigned char *data = malloc((size_t)h * stride);
    if (!data) return false;
    for (int y = 0; y < h; ++y) {
        uint32_t *row = (uint32_t *)(data + (size_t)y * stride);
        const uint8_t *p = rgba + (size_t)(flip_y ? h - 1 - y : y) * w * 4;
        for (int x = 0; x < w; ++x, p += 4) {
            uint32_t a = p[3];
            row[x] = a << 24 | ((p[0]*a+127)/255) << 16 |
                     ((p[1]*a+127)/255) << 8 | ((p[2]*a+127)/255);
        }
    }
    cairo_surface_t *s = cairo_image_surface_create_for_data(data, CAIRO_FORMAT_ARGB32, w, h, stride);
    bool ok = cairo_surface_status(s) == CAIRO_STATUS_SUCCESS &&
              cairo_surface_write_to_png(s, path) == CAIRO_STATUS_SUCCESS;
    cairo_surface_destroy(s);
    free(data);
    return ok;
}

struct FunVideoPipe {
    int fd;
    pid_t child;
    size_t bytes;
    bool failed;
};

static bool child_ok(pid_t pid)
{
    int status;
    pid_t got;
    do { got = waitpid(pid, &status, 0); } while (got < 0 && errno == EINTR);
    return got == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

FunVideoPipe *fun_video_pipe_open(const char *path, int w, int h, int fps)
{
    size_t bytes = frame_size(w, h);
    if (!path || !*path || !bytes || fps <= 0 || (w & 1) || (h & 1)) return NULL;
    /* Explicit file protocol also handles filenames beginning with '-' or containing ':'. */
    char *file = malloc(strlen(path) + 6);
    FunVideoPipe *vp = calloc(1, sizeof *vp);
    int video[2], startup[2];
    if (!file || !vp || pipe2(video, O_CLOEXEC) < 0) goto fail;
    strcpy(file, "file:");
    strcat(file, path);
    if (pipe2(startup, O_CLOEXEC) < 0) goto fail_video;
    char size[32], rate[16];
    snprintf(size, sizeof size, "%dx%d", w, h);
    snprintf(rate, sizeof rate, "%d", fps);
    char *args[] = {"ffmpeg","-y","-f","rawvideo","-pix_fmt","rgba","-s",size,"-r",rate,
        "-i","-","-vf","vflip","-c:v","libx264","-pix_fmt","yuv420p","-crf","17",
        "-preset","medium","-movflags","+faststart",file,NULL};
    pid_t pid = fork();
    if (pid == 0) {
        close(video[1]);
        close(startup[0]);
        if (dup2(video[0], STDIN_FILENO) >= 0 && fcntl(STDIN_FILENO, F_SETFD, 0) == 0) {
            if (video[0] != STDIN_FILENO) close(video[0]);
            execvp(args[0], args);
        }
        while (write(startup[1], "!", 1) < 0 && errno == EINTR) {}
        _exit(127);
    }
    close(startup[1]);
    char marker;
    ssize_t n;
    do { n = read(startup[0], &marker, 1); } while (n < 0 && errno == EINTR);
    close(startup[0]);
    if (pid < 0 || n != 0) {
        close(video[1]);
        close(video[0]);
        if (pid > 0) child_ok(pid);
        goto fail;
    }
    close(video[0]);
    free(file);
    *vp = (FunVideoPipe){video[1], pid, bytes, false};
    return vp;
fail_video:
    close(video[0]);
    close(video[1]);
fail:
    free(file);
    free(vp);
    return NULL;
}

bool fun_video_pipe_write_frame(FunVideoPipe *vp, const uint8_t *rgba)
{
    if (!vp || !rgba || vp->failed) return false;
    sigset_t sig, old, pending;
    sigemptyset(&sig);
    sigaddset(&sig, SIGPIPE);
    if (pthread_sigmask(SIG_BLOCK, &sig, &old) != 0) return false;
    sigpending(&pending);
    size_t left = vp->bytes;
    while (left) {
        ssize_t n = write(vp->fd, rgba, left > SSIZE_MAX ? SSIZE_MAX : left);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) {
            if (errno == EPIPE && !sigismember(&pending, SIGPIPE)) {
                struct timespec zero = {0};
                while (sigtimedwait(&sig, NULL, &zero) < 0 && errno == EINTR) {}
            }
            vp->failed = true;
            break;
        }
        rgba += n;
        left -= (size_t)n;
    }
    pthread_sigmask(SIG_SETMASK, &old, NULL);
    return !vp->failed;
}

bool fun_video_pipe_close(FunVideoPipe *vp)
{
    if (!vp) return false;
    bool closed = close(vp->fd) == 0;
    bool ok = child_ok(vp->child) && closed && !vp->failed;
    free(vp);
    return ok;
}
