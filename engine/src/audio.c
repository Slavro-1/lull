#define _GNU_SOURCE
#include "audio.h"

#include <pulse/error.h>
#include <pulse/simple.h>
#include <pthread.h>
#include <stdatomic.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

enum { RATE = 48000, BLOCK = 512, FFT = 256, HISTORY = 8192 };
#define TAU 6.2831853071795864769
#define DT ((float)BLOCK / RATE)

struct FunAudioEngine {
    pthread_mutex_t lock;
    pthread_cond_t changed;
    pthread_t capture, synth;
    atomic_uint refs;
    bool capturing, synthesizing, stop, enabled, chime, external_duck, click_pending;
    bool capture_enabled, capture_connected;
    FunSoundPreset preset, layer2_preset;
    float layer2_volume, duck_gain;
    float volume, weather_precip, weather_wind, click_hz;
    FunAudioSnapshot snapshot;
    /* Mono playback reference for identifying our own sound in the sink monitor. */
    float history[HISTORY];
    unsigned head, available;
};

static void release_audio(FunAudioEngine *e)
{
    if (atomic_fetch_sub(&e->refs, 1) != 1) return;
    pthread_cond_destroy(&e->changed);
    pthread_mutex_destroy(&e->lock);
    free(e);
}

static float unit(float x) { return fmaxf(0, fminf(1, x)); }

static bool audible(const FunAudioEngine *e)
{
    return e->enabled && e->volume > 0 && (e->preset != FUN_SOUND_NONE ||
           (e->layer2_preset != FUN_SOUND_NONE && e->layer2_volume > .005f));
}

static void retry(FunAudioEngine *e)
{
    struct timespec deadline;
    clock_gettime(CLOCK_REALTIME, &deadline);
    deadline.tv_nsec += 250000000;
    if (deadline.tv_nsec >= 1000000000) {
        deadline.tv_sec++;
        deadline.tv_nsec -= 1000000000;
    }
    pthread_mutex_lock(&e->lock);
    if (!e->stop) pthread_cond_timedwait(&e->changed, &e->lock, &deadline);
    pthread_mutex_unlock(&e->lock);
}

static pa_simple *stream(bool record)
{
    char name[1024];
    const char *monitor = NULL;
    if (record) {
        FILE *p = popen("pactl get-default-sink 2>/dev/null", "r");
        if (p) {
            if (fgets(name, sizeof name - 8, p)) {
                size_t end = strcspn(name, "\r\n");
                if (end && name[end]) {
                    strcpy(name + end, ".monitor");
                    monitor = name;
                }
            }
            if (pclose(p) != 0) monitor = NULL;
        }
        if (!monitor) return NULL;
    }
    pa_sample_spec ss = {PA_SAMPLE_FLOAT32LE, RATE, record ? 1 : 2};
    pa_buffer_attr attr = {UINT32_MAX, record ? UINT32_MAX : BLOCK * 2 * 4 * 3,
                           UINT32_MAX, UINT32_MAX, BLOCK * 4};
    int err;
    return pa_simple_new(NULL, "lull-stage", record ? PA_STREAM_RECORD : PA_STREAM_PLAYBACK,
                         monitor, record ? "spectrum" : "soundscape", &ss, NULL, &attr, &err);
}

typedef struct {
    float win[FFT], cs[FFT / 2], sn[FFT / 2], edges[FUN_AUDIO_BANDS + 1];
    float previous[FUN_AUDIO_BANDS], onset_floor;
    FunAudioSnapshot state;
} Analyzer;

static void analyzer_init(Analyzer *a)
{
    for (int i = 0; i < FFT; i++) a->win[i] = .5f - .5f * cos(TAU * i / (FFT - 1));
    for (int i = 0; i < FFT / 2; i++) {
        a->cs[i] = cos(TAU * i / FFT);
        a->sn[i] = -sin(TAU * i / FFT);
    }
    for (int b = 0; b <= FUN_AUDIO_BANDS; b++)
        a->edges[b] = 28 * pow(16000.0 / 28, (double)b / FUN_AUDIO_BANDS) * FFT / RATE;
}

static void spectrum(const Analyzer *a, const float *pcm, float mag[FFT / 2 + 1])
{
    float re[FFT], im[FFT] = {0};
    unsigned j = 0;
    for (unsigned i = 0; i < FFT; i++) {
        re[j] = pcm[i] * a->win[i];
        unsigned bit = FFT / 2;
        while (bit && (j & bit)) { j ^= bit; bit >>= 1; }
        j ^= bit;
    }
    for (int span = 2; span <= FFT; span *= 2) {
        for (int base = 0; base < FFT; base += span) {
            for (int k = 0; k < span / 2; k++) {
                int p = base + k, q = p + span / 2, w = k * (FFT / span);
                float x = re[q] * a->cs[w] - im[q] * a->sn[w];
                float y = re[q] * a->sn[w] + im[q] * a->cs[w];
                re[q] = re[p] - x; im[q] = im[p] - y;
                re[p] += x; im[p] += y;
            }
        }
    }
    for (int k = 0; k <= FFT / 2; k++) mag[k] += hypotf(re[k], im[k]) * (2.0f / (FFT - 1));
}

static float band_level(const float *mag, float low, float high)
{
    float integral = 0;
    for (float x = low; x < high;) {
        int k = (int)x;
        float end = fminf(high, k + 1);
        integral += (end - x) * (mag[k] + (mag[k + 1] - mag[k]) * ((end + x) * .5f - k));
        x = end;
    }
    return unit(log1pf(18 * integral / (high - low)) / logf(19));
}

static void analyze(Analyzer *a, FunAudioEngine *e, float *pcm, float dt,
                    FunAudioSource src, bool connected)
{
    float mag[FFT / 2 + 1] = {0}, power = 0;
    for (int i = 0; i < BLOCK; i++) {
        pcm[i] = isfinite(pcm[i]) ? fminf(1, fmaxf(-1, pcm[i])) : 0;
        power += pcm[i] * pcm[i];
    }
    for (int i = 0; i < BLOCK; i += FFT) spectrum(a, pcm + i, mag);
    FunAudioSnapshot *s = &a->state;
    float flux = 0, bass = 0, mid = 0, treble = 0;
    for (int b = 0; b < FUN_AUDIO_BANDS; b++) {
        float raw = band_level(mag, a->edges[b], a->edges[b + 1]);
        flux += fmaxf(0, raw - a->previous[b]) * (b <= 10 ? 2 : 1);
        a->previous[b] = raw;
        s->bands[b] += (raw - s->bands[b]) * (1 - expf(-dt / (raw > s->bands[b] ? .016f : .18f)));
        if (b <= 10) bass += s->bands[b];
        else if (b <= 34) mid += s->bands[b];
        else treble += s->bands[b];
    }
    s->bass = bass / 11; s->mid = mid / 24; s->treble = treble / 29;
    float rms = sqrtf(power / BLOCK);
    s->energy += (rms - s->energy) * (1 - expf(-dt / (rms > s->energy ? .025f : .18f)));
    bool playing = s->energy > .004f;
    s->external_playing = (src == FUN_AUDIO_SRC_MONITOR) && playing;
    s->active = unit(s->active + (playing ? dt / .6f : -dt / 2));
    s->beat = fmaxf(s->beat * expf(-dt / .21f), unit((flux - 1.6f * a->onset_floor - .09f) * .8f));
    a->onset_floor += (flux - a->onset_floor) * (1 - expf(-dt / .35f));
    s->source = src;
    pthread_mutex_lock(&e->lock);
    bool want_cap = e->capture_enabled;
    if ((src == FUN_AUDIO_SRC_MONITOR) == want_cap) {
        s->capture_enabled = want_cap;
        s->capture_connected = connected;
        e->snapshot = *s;
    }
    pthread_mutex_unlock(&e->lock);
}

static void subtract_playback(FunAudioEngine *e, float *pcm)
{
    float reference[HISTORY];
    pthread_mutex_lock(&e->lock);
    unsigned count = e->available, head = e->head;
    if (count >= BLOCK) memcpy(reference, e->history, sizeof reference);
    pthread_mutex_unlock(&e->lock);
    if (count < BLOCK) return;
    unsigned best = 0;
    float score = 0, power = 0;
    for (unsigned j = 0; j < BLOCK; j += 17) power += pcm[j] * pcm[j];
    if (power < 1e-10f) return;
    for (unsigned lag = BLOCK; lag <= count; lag++) {
        unsigned base = head - lag;
        float dot = 0, norm = 0;
        for (unsigned j = 0; j < BLOCK; j += 17) {
            float x = reference[(base + j) & (HISTORY - 1)];
            dot += x * pcm[j];
            norm += x * x;
        }
        float match = dot * fabsf(dot) / (norm + 1e-12f);
        if (match > score) { score = match; best = base; }
    }
    if (score < .18f * power) return;
    float dot = 0, norm = 0, total = 0;
    for (unsigned j = 0; j < BLOCK; j++) {
        float x = reference[(best + j) & (HISTORY - 1)];
        dot += x * pcm[j]; norm += x * x; total += pcm[j] * pcm[j];
    }
    if (dot <= 0 || dot * dot < .20f * norm * total) return;
    float gain = dot / (norm + 1e-12f);
    for (unsigned j = 0; j < BLOCK; j++) pcm[j] -= gain * reference[(best + j) & (HISTORY - 1)];
}

static void *capture_main(void *arg)
{
    FunAudioEngine *e = arg;
    Analyzer a = {0};
    analyzer_init(&a);
    pa_simple *p = NULL;
    for (;;) {
        pthread_mutex_lock(&e->lock);
        while (!e->stop && !e->capture_enabled) {
            if (p) {
                e->capture_connected = false;
                pthread_mutex_unlock(&e->lock);
                pa_simple_free(p);
                p = NULL;
                memset(&a.state, 0, sizeof a.state);
                memset(a.previous, 0, sizeof a.previous);
                a.onset_floor = 0;
                pthread_mutex_lock(&e->lock);
                if (!e->capture_enabled && !audible(e)) {
                    memset(&e->snapshot, 0, sizeof e->snapshot);
                    e->snapshot.source = FUN_AUDIO_SRC_OFF;
                }
            }
            if (e->stop || e->capture_enabled) break;
            pthread_cond_wait(&e->changed, &e->lock);
        }
        bool stop = e->stop;
        pthread_mutex_unlock(&e->lock);
        if (stop) break;

        if (!p) p = stream(true);
        pthread_mutex_lock(&e->lock);
        e->capture_connected = (p != NULL);
        pthread_mutex_unlock(&e->lock);
        float block[BLOCK];
        int err;
        if (p && pa_simple_read(p, block, sizeof block, &err) == 0) {
            subtract_playback(e, block);
            analyze(&a, e, block, DT, FUN_AUDIO_SRC_MONITOR, true);
        } else {
            if (p) { pa_simple_free(p); p = NULL; }
            pthread_mutex_lock(&e->lock);
            e->capture_connected = false;
            pthread_mutex_unlock(&e->lock);
            memset(block, 0, sizeof block);
            analyze(&a, e, block, .25f, FUN_AUDIO_SRC_MONITOR, false);
            retry(e);
        }
    }
    if (p) pa_simple_free(p);
    release_audio(e);
    return NULL;
}

/* =========================================================================
   PROCEDURAL WORLD SOUNDSCAPE SYNTHESIZER (20 Bespoke Acoustic Worlds)
   ========================================================================= */

typedef struct { float b[3], brown; uint32_t seed; } Noise;
typedef struct { float b0, b1, b2, a1, a2, z1, z2; } Biquad;
typedef struct {
    double phase;
    float hz, hz_vel, level, decay, pan, mod_hz, mod_depth;
} Tone;

/* Polyphonic Fender Rhodes + Upright Bass + Brush Jazz Trio (for hifi Vinyl world) */
typedef struct {
    double ph_c, ph_m;
    float hz, amp, decay, tine, pan;
    unsigned delay; /* staggered human roll samples */
} RhodesNote;

typedef struct {
    RhodesNote keys[8];
    double bass_ph, trem_ph;
    float bass_hz, bass_amp, bass_decay;
    Biquad lp_l, lp_r, brush_bp;
    uint64_t step_samples;
    unsigned bar, beat;
    float brush_env;
    bool initialized;
} JazzTrio;

typedef struct {
    Noise noise[2];
    Biquad color[2];
    Tone tone[6];
    double drone_ph[3];
    double lfo_ph;
    unsigned next;
    uint64_t clock_samples;
    float tick[2], bed[2], drone_gain;
    bool tick_odd;
} Voice;

typedef struct {
    float cutoff, q, pink, brown, bed, events, pitch, tail, strike;
    float swell_rate, swell_depth;
    float drone_hz, drone_fifth, drone_amp;
    int   mode; /* 0=standard, 1=jazz, 2=horology, 3=bubbles, 4=crickets, 5=loom, 6=bell, 7=chimes, 8=birds */
} Timbre;

static const Timbre palette[FUN_SOUND_COUNT] = {
    [FUN_SOUND_VINYL_JAZZ]      = {1650, .62f, .72f, .28f, .075f,  2.4f,  480, .010f, .028f, .18f, .15f,   0.0f, 1.500f, .000f, 1},
    [FUN_SOUND_RAIN_WINDOW]     = {2550, .66f, .80f, .20f, .330f, 18.0f,  790, .042f, .052f, .22f, .24f,   0.0f, 1.500f, .000f, 0},
    [FUN_SOUND_GLASSHOUSE]      = {3100, .70f, .74f, .26f, .220f,  5.5f, 1180, .065f, .040f, .24f, .32f,   0.0f, 1.500f, .000f, 8},
    [FUN_SOUND_ZEN_INK]         = { 680, 1.15f,.50f, .50f, .140f,  0.35f, 293.66f, 1.9f, .065f, .14f, .55f, 146.83f, 1.498f, .055f, 7},
    [FUN_SOUND_SNOW_TEMPLE]     = { 420, 1.25f,.45f, .55f, .280f,  0.14f, 164.81f, 4.2f, .095f, .17f, .68f, 110.00f, 1.500f, .032f, 6},
    [FUN_SOUND_HOROLOGY]        = { 950, .82f, .38f, .62f, .065f,  0.12f, 1120, .025f, .035f, .12f, .20f,  98.00f, 1.500f, .048f, 2},
    [FUN_SOUND_ORBITAL_RINGS]   = { 720, .95f, .32f, .68f, .120f,  0.62f, 659.25f, 2.3f, .065f, .11f, .42f,  65.41f, 1.498f, .090f, 7},
    [FUN_SOUND_DEEP_SWELL]      = {1320, .58f, .38f, .62f, .520f,  0.50f, 165,  .15f, .022f, .56f, .88f,   0.0f, 1.500f, .000f, 0},
    [FUN_SOUND_ABYSSAL_TIDE]    = { 540, .88f, .28f, .72f, .310f,  0.58f, 523.25f, 2.2f, .055f, .32f, .64f,  73.42f, 1.335f, .068f, 7},
    [FUN_SOUND_REEF_FLOW]       = {1650, .68f, .48f, .52f, .290f,  3.80f, 420,  .09f, .055f, .44f, .55f,   0.0f, 1.500f, .000f, 3},
    [FUN_SOUND_ORCHARD_DUSK]    = {1380, .75f, .55f, .45f, .135f,  1.25f, 2650, .18f, .030f, .21f, .34f,   0.0f, 1.500f, .000f, 4},
    [FUN_SOUND_COURTYARD]       = {1950, .78f, .62f, .38f, .175f,  2.60f, 620,  .22f, .062f, .26f, .36f,   0.0f, 1.500f, .000f, 3},
    [FUN_SOUND_HEARTH_ALCOVE]   = { 760, .74f, .26f, .74f, .290f,  4.50f, 310,  .032f,.095f, .25f, .32f,   0.0f, 1.500f, .000f, 0},
    [FUN_SOUND_AURORA_CHOIR]    = { 620, 1.30f,.54f, .46f, .240f,  0.32f, 587.33f, 2.8f, .050f, .13f, .62f, 110.00f, 1.500f, .095f, 7},
    [FUN_SOUND_STRATOS_AIR]     = { 520, 1.40f,.58f, .42f, .420f,  0.14f, 440,  1.8f, .032f, .19f, .72f, 130.81f, 1.498f, .050f, 0},
    [FUN_SOUND_PORCELAIN]       = { 980, .72f, .42f, .58f, .090f,  0.72f, 440.0f, 1.85f,.095f, .21f, .38f,   0.0f, 1.500f, .000f, 7},
    [FUN_SOUND_CRYSTAL_BOWL]    = { 860, .90f, .35f, .65f, .075f,  0.38f, 392.0f, 3.6f, .085f, .15f, .30f, 196.00f, 1.500f, .078f, 7},
    [FUN_SOUND_MAGNETIC_LAB]    = { 380, .92f, .22f, .78f, .220f,  0.40f, 180.0f, 0.9f, .038f, .28f, .45f,  60.00f, 2.000f, .092f, 0},
    [FUN_SOUND_OPTICAL_ATELIER] = { 820, .80f, .44f, .56f, .095f,  0.34f, 740.0f, 0.95f,.040f, .16f, .28f, 123.47f, 1.500f, .036f, 2},
    [FUN_SOUND_LOOM_PRESS]      = { 920, .86f, .52f, .48f, .210f,  0.55f, 260.0f, 0.25f,.038f, .42f, .62f,  87.31f, 1.500f, .028f, 5},
};

static float random_unit(Noise *n)
{
    uint32_t x = n->seed;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    n->seed = x;
    return (x >> 8) * (1.0f / 16777216.0f);
}

static float colored(Noise *n, const Timbre *t)
{
    float white = 2 * random_unit(n) - 1;
    n->b[0] = .99765f * n->b[0] + white * .099046f;
    n->b[1] = .96300f * n->b[1] + white * .2965164f;
    n->b[2] = .57000f * n->b[2] + white * 1.0526913f;
    float pink = .15f * (n->b[0] + n->b[1] + n->b[2] + white * .1848f);
    n->brown = .997f * n->brown + .036f * white;
    return pink * t->pink + n->brown * t->brown;
}

static void cutoff(Biquad *f, double hz, double q)
{
    if (hz < 35.0) hz = 35.0;
    if (hz > 14000.0) hz = 14000.0;
    double w = TAU * hz / RATE, c = cos(w), alpha = sin(w) / (2 * q);
    f->b0 = (1 - c) * .5 / (1 + alpha); f->b1 = 2 * f->b0; f->b2 = f->b0;
    f->a1 = -2 * c / (1 + alpha); f->a2 = (1 - alpha) / (1 + alpha);
}

static void bandpass(Biquad *f, double hz, double q)
{
    double w = TAU * hz / RATE, c = cos(w), alpha = sin(w) / (2 * q);
    f->b0 = alpha / (1 + alpha); f->b1 = 0.0; f->b2 = -alpha / (1 + alpha);
    f->a1 = -2 * c / (1 + alpha); f->a2 = (1 - alpha) / (1 + alpha);
}

static float filtered(Biquad *f, float x)
{
    float y = f->b0 * x + f->z1;
    f->z1 = f->b1 * x - f->a1 * y + f->z2;
    f->z2 = f->b2 * x - f->a2 * y;
    return y;
}

static void excite_ex(Tone *tone, float hz, float hz_vel, float amplitude, float seconds,
                      float pan, float mod_hz, float mod_depth)
{
    *tone = (Tone){0, hz, hz_vel, amplitude, expf(-1.0f / (RATE * fmaxf(seconds, 0.008f))), pan, mod_hz, mod_depth};
}

static void excite(Tone *tone, float hz, float amplitude, float seconds, float pan)
{
    excite_ex(tone, hz, 0.0f, amplitude, seconds, pan, 0.0f, 0.0f);
}

static void ring(Tone *t, float pair[2])
{
    if (t->level < .000018f) return;
    float env = t->level;
    if (t->mod_hz > 0.1f) {
        float m = 0.5f + 0.5f * sinf((float)(t->phase * (t->mod_hz / fmaxf(t->hz, 1.0f))));
        env *= (1.0f - t->mod_depth) + t->mod_depth * m;
    }
    float sample = env * (sin(t->phase) + .22 * sin(2.008 * t->phase) + .065 * sin(3.96 * t->phase));
    pair[0] += sample * (1 - t->pan);
    pair[1] += sample * t->pan;
    t->hz = fmaxf(40.0f, fminf(9000.0f, t->hz + t->hz_vel));
    t->phase += TAU * t->hz / RATE;
    t->level *= t->decay;
}

/* --- Midnight Lo-Fi Vinyl Jazz Trio Engine (Rhodes + Upright Bass + Brushes) --- */
static float midi_hz(int note) { return 440.0f * powf(2.0f, (note - 69) / 12.0f); }

static void jazz_trigger_rhodes(JazzTrio *j, int midi, float vel, float sustain_sec, float pan, unsigned delay)
{
    int slot = 0;
    float quiet = 1e9f;
    for (int i = 0; i < 8; ++i) {
        if (j->keys[i].amp < quiet) { quiet = j->keys[i].amp; slot = i; }
    }
    j->keys[slot] = (RhodesNote){
        .ph_c = 0.0, .ph_m = 0.0,
        .hz = midi_hz(midi),
        .amp = vel,
        .decay = expf(-1.0f / (RATE * sustain_sec)),
        .tine = vel * 1.65f,
        .pan = pan,
        .delay = delay
    };
}

static void jazz_step(JazzTrio *j, Noise *rng)
{
    /* Three rotating 8-bar midnight jazz progressions (24-bar seamless cycle so long sessions stay fresh):
       0: Modal D Minor / Cmaj9   1: Warm Fmaj9 Bossa-Jazz   2: Late-Night Bbmaj9 Ballad */
    static const int chords[3][8][5] = {
        {
            {50, 53, 57, 60, 64}, /* Dm9 */
            {47, 53, 57, 59, 64}, /* G13 */
            {48, 52, 55, 59, 62}, /* Cmaj9 */
            {45, 52, 55, 61, 65}, /* A7b13 */
            {50, 53, 60, 64, 67}, /* Dm11 */
            {47, 53, 57, 62, 64}, /* Bm7b5 */
            {45, 52, 55, 59, 64}, /* Am9 */
            {50, 54, 60, 64, 66}, /* D9 */
        },
        {
            {53, 57, 60, 64, 67}, /* Fmaj9 */
            {50, 53, 57, 60, 64}, /* Dm9 */
            {55, 58, 62, 65, 69}, /* Gm9 */
            {48, 52, 58, 62, 64}, /* C13 */
            {57, 60, 64, 67, 71}, /* Am9 */
            {50, 54, 60, 63, 66}, /* D7#9 */
            {55, 58, 62, 65, 69}, /* Gm9 */
            {48, 52, 58, 61, 65}, /* C7b9 */
        },
        {
            {46, 50, 53, 57, 60}, /* Bbmaj9 */
            {55, 58, 62, 65, 69}, /* Gm9 */
            {48, 51, 55, 58, 62}, /* Cm9 */
            {53, 57, 60, 63, 67}, /* F13 */
            {50, 53, 57, 60, 64}, /* Dm9 */
            {55, 59, 62, 65, 68}, /* G7b9 */
            {48, 51, 55, 58, 62}, /* Cm9 */
            {53, 57, 60, 63, 66}, /* F7b9 */
        },
    };
    static const int bass_root[3][8] = {
        {38, 43, 36, 45, 38, 40, 45, 38},
        {41, 38, 43, 36, 45, 38, 43, 36},
        {34, 43, 36, 41, 38, 43, 36, 41},
    };
    static const int bass_fifth[3][8] = {
        {45, 38, 43, 40, 45, 47, 40, 45},
        {48, 45, 50, 43, 40, 45, 50, 43},
        {41, 50, 43, 48, 45, 38, 43, 48},
    };
    static const int melody_pool[3][8] = {
        {69, 71, 72, 74, 76, 67, 65, 64},
        {69, 72, 74, 76, 77, 79, 67, 65},
        {70, 72, 74, 77, 79, 75, 69, 67},
    };

    unsigned prog = (j->bar / 8u) % 3u;
    unsigned b = j->bar & 7u;
    unsigned bt = j->beat & 3u;

    /* Warm upright double bass on beat 1 (root) and beat 3 (walking 5th/approach) */
    if (bt == 0) {
        j->bass_hz = midi_hz(bass_root[prog][b]);
        j->bass_amp = 0.22f;
        j->bass_decay = expf(-1.0f / (RATE * 1.45f));
        /* Soft human-rolled Rhodes chord on beat 1 */
        for (int n = 0; n < 5; ++n) {
            float vel = 0.080f * (0.85f + 0.30f * random_unit(rng));
            float pan = 0.28f + 0.44f * ((float)n / 4.0f);
            unsigned roll = (unsigned)(n * (880 + (int)(random_unit(rng) * 420)));
            jazz_trigger_rhodes(j, chords[prog][b][n], vel, 2.75f, pan, roll);
        }
        j->brush_env = 0.14f;
    } else if (bt == 1) {
        j->brush_env = 0.22f; /* soft brushed backbeat */
    } else if (bt == 2) {
        j->bass_hz = midi_hz(bass_fifth[prog][b]);
        j->bass_amp = 0.16f;
        j->bass_decay = expf(-1.0f / (RATE * 1.15f));
        j->brush_env = 0.11f;
        /* Sparse midnight Rhodes/vibraphone sigh */
        if (random_unit(rng) < 0.65f) {
            int mnote = melody_pool[prog][(unsigned)(random_unit(rng) * 8.0f) & 7u];
            jazz_trigger_rhodes(j, mnote, 0.066f, 2.15f, 0.32f + 0.36f * random_unit(rng), 600);
        }
    } else {
        j->brush_env = 0.19f;
        if (random_unit(rng) < 0.45f) {
            for (int n = 1; n < 4; ++n) {
                jazz_trigger_rhodes(j, chords[prog][b][n], 0.046f, 1.35f, 0.34f + 0.16f * n,
                                    (unsigned)(RATE * 0.24f + n * 700));
            }
        }
    }

    j->beat++;
    if (j->beat >= 4) { j->beat = 0; j->bar++; }
}

static void jazz_sample(JazzTrio *j, Voice *v, float pair[2])
{
    if (!j->initialized) {
        cutoff(&j->lp_l, 2250.0, 0.68);
        cutoff(&j->lp_r, 2250.0, 0.68);
        bandpass(&j->brush_bp, 4200.0, 1.4);
        j->step_samples = 1; /* trigger first chord right away */
        j->initialized = true;
    }
    /* ~66 BPM = 0.909s per quarter beat */
    const uint64_t beat_len = (uint64_t)(RATE * 0.91f);
    if (j->step_samples <= 1) {
        jazz_step(j, &v->noise[0]);
        j->step_samples = beat_len;
    } else {
        j->step_samples--;
    }

    /* Peterson vintage Rhodes stereo tremolo (~2.8 Hz) */
    j->trem_ph += TAU * 2.8 / RATE;
    if (j->trem_ph >= TAU) j->trem_ph -= TAU;
    float trem = 0.22f * (float)sin(j->trem_ph);
    float pan_l = 0.88f - trem;
    float pan_r = 0.88f + trem;

    float rl = 0.0f, rr = 0.0f;
    for (int i = 0; i < 8; ++i) {
        RhodesNote *k = &j->keys[i];
        if (k->amp < 0.00015f) continue;
        if (k->delay > 0) { k->delay--; continue; }
        /* Warm Rhodes tine FM: fast-decaying bell transient into pure mellow sine */
        float mod = sinf((float)k->ph_m) * (k->tine * 0.85f) + sinf((float)(k->ph_m * 3.5)) * (k->tine * 0.14f);
        float s = sinf((float)k->ph_c + mod) * k->amp;
        rl += s * (1.0f - k->pan);
        rr += s * k->pan;
        k->ph_c += TAU * k->hz / RATE;
        k->ph_m += TAU * (k->hz * 2.002f) / RATE;
        k->amp *= k->decay;
        k->tine *= 0.99935f;
    }
    /* Tube preamp soft-clip + mellow low-pass */
    rl = filtered(&j->lp_l, tanhf(rl * 1.45f) * 0.72f) * pan_l;
    rr = filtered(&j->lp_r, tanhf(rr * 1.45f) * 0.72f) * pan_r;

    /* Warm upright double bass (center-warm acoustic resonance) */
    float bass = 0.0f;
    if (j->bass_amp > 0.00015f) {
        bass = j->bass_amp * (0.86f * sinf((float)j->bass_ph) + 0.14f * sinf((float)(j->bass_ph * 2.0)));
        j->bass_ph += TAU * j->bass_hz / RATE;
        j->bass_amp *= j->bass_decay;
    }

    /* Whisper-soft brushed snare/ride air */
    float wnoise = 2.0f * random_unit(&v->noise[1]) - 1.0f;
    float brush = filtered(&j->brush_bp, wnoise) * j->brush_env * 0.18f;
    j->brush_env *= 0.99958f;

    pair[0] += rl + bass * 0.76f + brush * 0.65f;
    pair[1] += rr + bass * 0.76f + brush * 1.15f;
}

static void shape(Voice *v, int id, double seconds, float w_precip, float w_wind)
{
    const Timbre *t = &palette[id];
    float weather_boost = 1.0f;
    if (id == FUN_SOUND_RAIN_WINDOW || id == FUN_SOUND_GLASSHOUSE || id == FUN_SOUND_COURTYARD) {
        weather_boost = 1.0f + w_precip * 0.42f;
    } else if (id == FUN_SOUND_STRATOS_AIR || id == FUN_SOUND_SNOW_TEMPLE || id == FUN_SOUND_AURORA_CHOIR) {
        weather_boost = 1.0f + w_wind * 0.35f;
    }
    for (int ch = 0; ch < 2; ch++) {
        double slow = .5 + .5 * sin(seconds * t->swell_rate + .35 * ch + id * 1.13);
        double swell = slow * (.76 + .24 * sin(seconds * (t->swell_rate * .31) + id));
        float depth = t->swell_depth;
        cutoff(&v->color[ch], t->cutoff * (1 - depth * .68 + depth * swell) * (0.95f + 0.15f * weather_boost), t->q);
        v->bed[ch] = t->bed * (1 - depth * .85 + depth * .85 * swell) * weather_boost;
    }
    v->drone_gain = t->drone_amp * (0.80f + 0.20f * (float)sin(seconds * 0.17 + id));
}

static void voice_sample(Voice *v, JazzTrio *jazz, int id, float w_precip, float pair[2])
{
    const Timbre *t = &palette[id];
    float left = colored(&v->noise[0], t), right = colored(&v->noise[1], t);

    /* Procedural event generator tailored to each world's acoustic character */
    if (t->mode == 2) {
        /* Horology / Optical Atelier: calm precision 1 Hz damped escapement pulse */
        v->clock_samples++;
        uint64_t period = (id == FUN_SOUND_HOROLOGY) ? (uint64_t)RATE : (uint64_t)(RATE * 2.4f);
        if (v->clock_samples >= period) {
            v->clock_samples = 0;
            v->tick_odd = !v->tick_odd;
            float base_hz = (id == FUN_SOUND_HOROLOGY)
                          ? (v->tick_odd ? 1240.0f : 1080.0f)
                          : (v->tick_odd ? 940.0f : 780.0f);
            float amp = (id == FUN_SOUND_HOROLOGY) ? 0.032f : 0.018f;
            excite(&v->tone[v->next++ % 6], base_hz, amp, 0.022f, v->tick_odd ? 0.46f : 0.54f);
            v->tick[0] += amp * 0.35f;
            v->tick[1] += amp * 0.35f;
        }
    }

    float ev_rate = t->events;
    if (id == FUN_SOUND_RAIN_WINDOW || id == FUN_SOUND_GLASSHOUSE || id == FUN_SOUND_COURTYARD) {
        ev_rate *= (1.0f + w_precip * 0.85f);
    }
    if (random_unit(&v->noise[0]) < ev_rate / RATE) {
        float u = random_unit(&v->noise[1]);
        float pan = .14f + .72f * random_unit(&v->noise[0]);
        if (t->mode == 7) {
            /* Pure just-intonation pentatonic chimes / glass harp / crystal harmonics */
            static const float notes[] = {1.0f, 1.125f, 1.25f, 1.5f, 1.6667f, 2.0f};
            float ratio = notes[(unsigned)(u * 6.0f) % 6];
            excite(&v->tone[v->next++ % 6], t->pitch * ratio, t->strike * (.45f + .55f * u), t->tail, pan);
        } else if (t->mode == 3) {
            /* Rising pitch-chirped water droplets / reef bubbles */
            float hz = t->pitch * (0.72f + 0.78f * u);
            float vel = (id == FUN_SOUND_REEF_FLOW) ? 0.042f : 0.018f;
            excite_ex(&v->tone[v->next++ % 6], hz, vel, t->strike * (.45f + .55f * u), t->tail, pan, 0.0f, 0.0f);
        } else if (t->mode == 4) {
            /* Soft twilight orchard crickets (gentle 14 Hz tremolo chirp) */
            float hz = t->pitch * (0.94f + 0.14f * u);
            excite_ex(&v->tone[v->next++ % 6], hz, 0.0f, t->strike * (.45f + .55f * u), t->tail, pan, 14.0f, 0.75f);
        } else if (t->mode == 6) {
            /* Deep resonant bronze bonsho temple bell */
            float hz = t->pitch * (u > 0.5f ? 1.0f : 1.333f);
            excite(&v->tone[v->next++ % 6], hz, t->strike * 0.85f, t->tail, 0.42f + 0.16f * u);
            excite(&v->tone[v->next++ % 6], hz * 2.01f, t->strike * 0.28f, t->tail * 0.65f, 0.58f - 0.16f * u);
        } else if (t->mode == 8) {
            /* Glasshouse: soft water drops + rare delicate distant morning bird trill */
            if (u > 0.90f) {
                excite_ex(&v->tone[v->next++ % 6], 2150.0f + 500.0f * (u - 0.9f) * 10.0f, -0.028f,
                          0.022f, 0.16f, pan, 22.0f, 0.6f);
            } else {
                excite_ex(&v->tone[v->next++ % 6], t->pitch * (0.65f + 0.55f * u), 0.015f,
                          t->strike * (0.4f + 0.6f * u), t->tail, pan, 0.0f, 0.0f);
            }
        } else if (t->mode == 5) {
            /* Textile loom / letterpress whisper */
            excite(&v->tone[v->next++ % 6], t->pitch * (0.85f + 0.30f * u), t->strike * 0.6f, t->tail, pan);
            v->tick[0] += (1 - pan) * 0.024f;
            v->tick[1] += pan * 0.024f;
        } else {
            excite(&v->tone[v->next++ % 6], t->pitch * (.72f + .68f * u), t->strike * (.5f + .5f * u), t->tail, pan);
            if (id == FUN_SOUND_HEARTH_ALCOVE || id == FUN_SOUND_VINYL_JAZZ) {
                v->tick[0] += (1 - pan) * t->strike;
                v->tick[1] += pan * t->strike;
            }
        }
    }

    for (int ch = 0; ch < 2; ch++) {
        float bed = ch ? .38f * left + .82f * right : .82f * left + .38f * right;
        pair[ch] = filtered(&v->color[ch], bed * v->bed[ch] + v->tick[ch]);
        v->tick[ch] *= .94f;
    }

    /* Warm continuous harmonic drone / pad for atmospheric, cosmic, zen & lab worlds */
    if (t->drone_amp > 0.001f && t->drone_hz > 10.0f) {
        double f0 = t->drone_hz;
        double f1 = f0 * t->drone_fifth;
        double f2 = f0 * 2.0015;
        float breath = 0.5f + 0.5f * (float)sin(v->lfo_ph);
        v->lfo_ph += TAU * 0.085 / RATE;
        float d0 = (float)sin(v->drone_ph[0]);
        float d1 = (float)sin(v->drone_ph[1]) * (0.45f + 0.25f * breath);
        float d2 = (float)sin(v->drone_ph[2]) * 0.18f;
        float g = v->drone_gain;
        pair[0] += g * (d0 + d1 * 0.85f + d2 * 1.1f);
        pair[1] += g * (d0 + d1 * 1.15f + d2 * 0.9f);
        v->drone_ph[0] += TAU * f0 / RATE;
        v->drone_ph[1] += TAU * f1 / RATE;
        v->drone_ph[2] += TAU * f2 / RATE;
    }

    for (int i = 0; i < 6; i++) ring(&v->tone[i], pair);

    if (t->mode == 1) {
        jazz_sample(jazz, v, pair);
    }
}

enum { AP1_L = 556, AP1_R = 579, AP2_L = 441, AP2_R = 463 };

typedef struct {
    Voice voice[FUN_SOUND_COUNT];
    JazzTrio jazz;
    Tone bell[3];
    Tone click_tone;
    float weights[FUN_SOUND_COUNT], start[FUN_SOUND_COUNT], gain;
    unsigned fade;
    uint64_t frames;
    FunSoundPreset target;
    /* Subtle Schroeder stereo allpass room diffuser for enveloping spatial depth */
    float ap1_l[AP1_L], ap1_r[AP1_R], ap2_l[AP2_L], ap2_r[AP2_R];
    unsigned ap1_i, ap2_i;
} Mixer;

static float allpass(float *buf, unsigned idx, float x, float g)
{
    float d = buf[idx];
    float v = x + g * d;
    buf[idx] = v;
    return d - g * v;
}

static void render_layer(Mixer *m, FunSoundPreset preset, float volume, bool bell,
                bool click_on, float click_hz, float w_precip, float w_wind, float *out)
{
    if (preset != m->target) {
        memcpy(m->start, m->weights, sizeof m->weights);
        m->fade = 0;
        m->target = preset;
    }
    if (bell) {
        excite(&m->bell[0], 392, .13f, 1.25f, .42f);
        excite(&m->bell[1], 588, .055f, 1.05f, .64f);
        excite(&m->bell[2], 784, .025f, .78f, .34f);
    }
    if (click_on) {
        excite(&m->click_tone, click_hz > 100.0f ? click_hz : 620.0f, 0.045f, 0.016f, 0.50f);
    }
    for (int id = 1; id < FUN_SOUND_COUNT; id++)
        if ((FunSoundPreset)id == preset || m->weights[id] > 0)
            shape(&m->voice[id], id, (double)m->frames / RATE, w_precip, w_wind);

    unsigned fade_samples = (unsigned)(2.5f * RATE);
    for (int i = 0; i < BLOCK; i++) {
        if (m->fade < fade_samples) m->fade++;
        float progress = (float)m->fade / (float)fade_samples;
        progress = progress * progress * (3.0f - 2.0f * progress);
        float pair[2] = {0};
        for (int id = 1; id < FUN_SOUND_COUNT; id++) {
            float target = (FunSoundPreset)id == preset ? 1 : 0;
            float weight = m->start[id] * (1 - progress) + target * progress;
            m->weights[id] = weight;
            if (weight <= 0.0001f) continue;
            float sound[2] = {0, 0};
            voice_sample(&m->voice[id], &m->jazz, id, w_precip, sound);
            pair[0] += weight * sound[0];
            pair[1] += weight * sound[1];
        }
        for (int j = 0; j < 3; j++) ring(&m->bell[j], pair);
        ring(&m->click_tone, pair);

        /* Subtle binaural room diffusion */
        float dl = allpass(m->ap1_l, m->ap1_i % AP1_L, pair[0] + 0.14f * pair[1], 0.42f);
        float dr = allpass(m->ap1_r, m->ap1_i % AP1_R, pair[1] + 0.14f * pair[0], 0.42f);
        dl = allpass(m->ap2_l, m->ap2_i % AP2_L, dl, 0.34f);
        dr = allpass(m->ap2_r, m->ap2_i % AP2_R, dr, 0.34f);
        m->ap1_i++;
        m->ap2_i++;
        pair[0] = pair[0] * 0.78f + dl * 0.24f;
        pair[1] = pair[1] * 0.78f + dr * 0.24f;

        m->gain += (volume - m->gain) * .001f;
        for (int ch = 0; ch < 2; ch++) {
            out[2 * i + ch] += pair[ch] * m->gain;
        }
    }
    m->frames += BLOCK;
}

typedef struct {
    FunSoundPreset preset, bed;
    float volume, bed_volume;
} PlaybackMix;

static void *synth_main(void *arg)
{
    enum { FADE_IN = RATE * 60 / 1000, FADE_OUT = RATE * 120 / 1000,
           ZERO_TAIL = RATE * 10 / 1000 };
    FunAudioEngine *e = arg;
    Mixer *m = calloc(2, sizeof *m);
    if (!m) { release_audio(e); return NULL; }
    Mixer *bed = m + 1;
    Analyzer synth_analyzer = {0};
    analyzer_init(&synth_analyzer);
    float duck_gain = 1;
    for (unsigned layer = 0; layer < 2; ++layer)
        for (unsigned id = 1; id < FUN_SOUND_COUNT; ++id)
            for (unsigned ch = 0; ch < 2; ++ch)
                m[layer].voice[id].noise[ch].seed = 0x6ab014d9u * (2 * id + ch + 47 * layer);
    pa_simple *p = NULL;
    PlaybackMix mix = {0};
    float envelope = 0.0f, fade_start = 0.0f;
    unsigned fade_frame = 0, zero_frames = 0;
    bool fading_out = false;
    for (;;) {
        pthread_mutex_lock(&e->lock);
        bool stop = e->stop;
        bool requested = !stop && audible(e);
        if (!p && !requested) {
            e->available = 0;
            e->duck_gain = duck_gain = 1;
            e->chime = false;
            if (!e->capture_enabled) {
                memset(&e->snapshot, 0, sizeof e->snapshot);
                e->snapshot.source = FUN_AUDIO_SRC_OFF;
            }
            if (!stop) pthread_cond_wait(&e->changed, &e->lock);
            pthread_mutex_unlock(&e->lock);
            if (stop) break;
            continue;
        }
        if (requested) {
            FunSoundPreset layer2 = e->layer2_volume > .005f ? e->layer2_preset : FUN_SOUND_NONE;
            mix = (PlaybackMix){e->preset, layer2, e->volume, e->layer2_volume};
        }
        float w_precip = e->weather_precip;
        float w_wind = e->weather_wind;
        bool duck = e->external_duck || e->snapshot.external_playing;
        bool bell = requested && e->chime;
        bool click_on = requested && e->click_pending;
        float click_hz = e->click_hz;
        if (p) { e->chime = false; e->click_pending = false; }
        pthread_mutex_unlock(&e->lock);
        if (!p) {
            p = stream(false);
            if (!p) retry(e);
            envelope = fade_start = 0.0f;
            fade_frame = zero_frames = 0;
            fading_out = false;
            continue;
        }
        if (fading_out == requested) {
            fading_out = !requested;
            fade_start = envelope;
            fade_frame = zero_frames = 0;
            if (fading_out && m->gain == 0.0f && bed->gain == 0.0f) fade_frame = FADE_OUT;
        }

        float buffer[2 * BLOCK] = {0};
        if (!fading_out || fade_frame < FADE_OUT) {
            render_layer(m, mix.preset, mix.volume, bell, click_on, click_hz, w_precip, w_wind, buffer);
            if (mix.bed != FUN_SOUND_NONE || bed->target != FUN_SOUND_NONE || bed->gain > .0001f ||
                bed->fade < (unsigned)(2.5f * RATE)) {
                float gain = mix.bed == FUN_SOUND_NONE ? 0.0f : mix.volume * mix.bed_volume;
                render_layer(bed, mix.bed, gain, false, false, 0, w_precip, w_wind, buffer);
            }
        }
        float duck_target = duck ? 0 : 1;
        float duck_rate = 1 - expf(-1.0f / (RATE * (duck ? .28f : 1.60f)));
        float mono[BLOCK];
        for (int i = 0; i < BLOCK; ++i) {
            duck_gain += (duck_target - duck_gain) * duck_rate;
            unsigned frames = fading_out ? FADE_OUT : FADE_IN;
            if (fade_frame < frames) {
                float t = (float)++fade_frame / (float)frames;
                t = t * t * (3.0f - 2.0f * t);
                envelope = fading_out ? fade_start * (1.0f - t) : fade_start + (1.0f - fade_start) * t;
            } else if (fading_out) {
                envelope = 0.0f;
                ++zero_frames;
            }
            /* Boost the whole mix before soft clipping so both layers and UI sounds
               get the same lift while loud peaks stay within the output range. */
            const float output_gain = 2.25f * duck_gain * envelope;
            buffer[2 * i] = tanhf(buffer[2 * i] * output_gain);
            buffer[2 * i + 1] = tanhf(buffer[2 * i + 1] * output_gain);
            mono[i] = .5f * (buffer[2 * i] + buffer[2 * i + 1]);
        }
        int err;
        if (pa_simple_write(p, buffer, sizeof buffer, &err) < 0) {
            pa_simple_free(p);
            p = NULL;
            pthread_mutex_lock(&e->lock);
            e->available = 0;
            pthread_mutex_unlock(&e->lock);
            if (!stop) retry(e);
        } else if (fading_out && zero_frames >= ZERO_TAIL) {
            pa_simple_drain(p, &err);
            pa_simple_free(p);
            p = NULL;
            m->gain = bed->gain = 0.0f;
            memset(m->bell, 0, sizeof m->bell);
            memset(&m->click_tone, 0, sizeof m->click_tone);
            memset(&synth_analyzer.state, 0, sizeof synth_analyzer.state);
            memset(synth_analyzer.previous, 0, sizeof synth_analyzer.previous);
            synth_analyzer.onset_floor = 0;
        } else if (!stop) {
            pthread_mutex_lock(&e->lock);
            e->duck_gain = duck_gain;
            for (int i = 0; i < BLOCK; i++)
                e->history[e->head++ & (HISTORY - 1)] = mono[i];
            if (e->available < HISTORY) e->available += BLOCK;
            bool cap_on = e->capture_enabled;
            pthread_mutex_unlock(&e->lock);
            if (!cap_on) {
                analyze(&synth_analyzer, e, mono, DT, FUN_AUDIO_SRC_AMBIENT, false);
            }
        }
    }
    if (p) pa_simple_free(p);
    free(m);
    release_audio(e);
    return NULL;
}

FunAudioEngine *fun_audio_create(bool capture, bool synth)
{
    FunAudioEngine *e = calloc(1, sizeof *e);
    if (!e) return NULL;
    if (pthread_mutex_init(&e->lock, NULL)) { free(e); return NULL; }
    if (pthread_cond_init(&e->changed, NULL)) {
        pthread_mutex_destroy(&e->lock);
        free(e);
        return NULL;
    }
    e->duck_gain = 1;
    atomic_init(&e->refs, 1);
    if (capture) {
        atomic_fetch_add(&e->refs, 1);
        if (pthread_create(&e->capture, NULL, capture_main, e)) {
            release_audio(e);
            goto fail;
        }
        e->capturing = true;
    }
    if (synth) {
        atomic_fetch_add(&e->refs, 1);
        if (pthread_create(&e->synth, NULL, synth_main, e)) {
            release_audio(e);
            goto fail;
        }
        e->synthesizing = true;
    }
    return e;
fail:
    fun_audio_destroy(e);
    return NULL;
}

void fun_audio_destroy(FunAudioEngine *e)
{
    if (!e) return;
    pthread_mutex_lock(&e->lock);
    e->stop = true;
    pthread_cond_broadcast(&e->changed);
    pthread_mutex_unlock(&e->lock);
    /* PulseAudio's simple I/O can block during server failure. Each worker
       owns a reference until it returns, even if the caller stops waiting. */
    struct timespec deadline;
    clock_gettime(CLOCK_MONOTONIC, &deadline);
    deadline.tv_nsec += 195000000;
    if (deadline.tv_nsec >= 1000000000) {
        ++deadline.tv_sec;
        deadline.tv_nsec -= 1000000000;
    }
    if (e->synthesizing && pthread_clockjoin_np(e->synth, NULL, CLOCK_MONOTONIC, &deadline))
        pthread_detach(e->synth);
    if (e->capturing && pthread_clockjoin_np(e->capture, NULL, CLOCK_MONOTONIC, &deadline))
        pthread_detach(e->capture);
    release_audio(e);
}

void fun_audio_get_snapshot(FunAudioEngine *e, FunAudioSnapshot *out)
{
    if (!out) return;
    if (!e) { *out = (FunAudioSnapshot){0}; return; }
    pthread_mutex_lock(&e->lock);
    *out = e->snapshot;
    pthread_mutex_unlock(&e->lock);
}

void fun_audio_set_soundscape(FunAudioEngine *e, FunSoundPreset preset, float volume, bool enabled)
{
    if (!e) return;
    pthread_mutex_lock(&e->lock);
    e->preset = (unsigned)preset < FUN_SOUND_COUNT ? preset : FUN_SOUND_NONE;
    e->volume = unit(volume);
    e->enabled = enabled;
    pthread_cond_broadcast(&e->changed);
    pthread_mutex_unlock(&e->lock);
}

void fun_audio_set_layer2(FunAudioEngine *e, FunSoundPreset preset, float volume)
{
    if (!e) return;
    pthread_mutex_lock(&e->lock);
    e->layer2_preset = (unsigned)preset < FUN_SOUND_COUNT ? preset : FUN_SOUND_NONE;
    e->layer2_volume = unit(volume);
    pthread_cond_broadcast(&e->changed);
    pthread_mutex_unlock(&e->lock);
}

void fun_audio_set_capture_enabled(FunAudioEngine *e, bool enabled)
{
    if (!e) return;
    pthread_mutex_lock(&e->lock);
    if (e->capture_enabled != enabled) {
        e->capture_enabled = enabled;
        if (!enabled) {
            e->capture_connected = false;
            if (!audible(e)) {
                memset(&e->snapshot, 0, sizeof e->snapshot);
                e->snapshot.source = FUN_AUDIO_SRC_OFF;
            } else {
                e->snapshot.capture_enabled = false;
                e->snapshot.capture_connected = false;
                e->snapshot.external_playing = false;
                e->snapshot.source = FUN_AUDIO_SRC_AMBIENT;
            }
        } else {
            e->snapshot.capture_enabled = true;
            e->snapshot.source = FUN_AUDIO_SRC_MONITOR;
        }
        pthread_cond_broadcast(&e->changed);
    }
    pthread_mutex_unlock(&e->lock);
}

bool fun_audio_get_capture_enabled(FunAudioEngine *e)
{
    if (!e) return false;
    pthread_mutex_lock(&e->lock);
    bool on = e->capture_enabled;
    pthread_mutex_unlock(&e->lock);
    return on;
}

bool fun_audio_is_ducked(FunAudioEngine *e)
{
    if (!e) return false;
    pthread_mutex_lock(&e->lock);
    bool ducked = e->duck_gain < .85f;
    pthread_mutex_unlock(&e->lock);
    return ducked;
}

void fun_audio_set_external_duck(FunAudioEngine *e, bool external_media_playing)
{
    if (!e) return;
    pthread_mutex_lock(&e->lock);
    e->external_duck = external_media_playing;
    pthread_mutex_unlock(&e->lock);
}

void fun_audio_set_weather(FunAudioEngine *e, float precip, float wind_norm)
{
    if (!e) return;
    pthread_mutex_lock(&e->lock);
    e->weather_precip = unit(precip);
    e->weather_wind = unit(wind_norm);
    pthread_mutex_unlock(&e->lock);
}

void fun_audio_trigger_chime(FunAudioEngine *e)
{
    if (!e) return;
    pthread_mutex_lock(&e->lock);
    e->chime = audible(e);
    pthread_mutex_unlock(&e->lock);
}

void fun_audio_trigger_click(FunAudioEngine *e, float hz)
{
    if (!e) return;
    pthread_mutex_lock(&e->lock);
    if (audible(e)) {
        e->click_hz = hz > 100.0f ? hz : 620.0f;
        e->click_pending = true;
    }
    pthread_mutex_unlock(&e->lock);
}

static const char *const kNames[FUN_SOUND_COUNT] = {
    "none",
    "vinyl_jazz",
    "window_rain",
    "glasshouse",
    "zen_ink",
    "snow_temple",
    "horology",
    "orbital_rings",
    "deep_swell",
    "abyssal_tide",
    "reef_flow",
    "orchard_dusk",
    "courtyard",
    "hearth_alcove",
    "aurora_choir",
    "stratos_air",
    "porcelain",
    "crystal_bowl",
    "magnetic_lab",
    "optical_atelier",
    "loom_press",
};

static const char *const kLabels[FUN_SOUND_COUNT] = {
    "Silent",
    "Vinyl Jazz Trio",
    "Midnight Rain",
    "Glasshouse Mist",
    "Zen Brush & Ink",
    "Snow Temple Bell",
    "Horology Orrery",
    "Saturnian Rings",
    "Deep Ocean Swell",
    "Abyssal Tide",
    "Coral Reef Flow",
    "Orchard Dusk",
    "Courtyard Water",
    "Cedar Hearth",
    "Aurora Choir",
    "Stratosphere",
    "Porcelain Chimes",
    "Quartz Singing Bowl",
    "Magnetic Lab Hum",
    "Optical Atelier",
    "Loom & Press",
};

const char *fun_audio_preset_name(FunSoundPreset preset)
{
    return (unsigned)preset < FUN_SOUND_COUNT ? kNames[preset] : "none";
}

const char *fun_audio_preset_label(FunSoundPreset preset)
{
    return (unsigned)preset < FUN_SOUND_COUNT ? kLabels[preset] : "Silent";
}

FunSoundPreset fun_audio_preset_from_name(const char *name)
{
    if (!name || !*name) return FUN_SOUND_NONE;
    for (unsigned i = 0; i < FUN_SOUND_COUNT; i++) {
        if (!strcasecmp(name, kNames[i])) return (FunSoundPreset)i;
    }
    /* Backward-compatible legacy preset aliases */
    if (!strcasecmp(name, "vinyl") || !strcasecmp(name, "jazz")) return FUN_SOUND_VINYL_JAZZ;
    if (!strcasecmp(name, "rain") || !strcasecmp(name, "rain_window")) return FUN_SOUND_RAIN_WINDOW;
    if (!strcasecmp(name, "ocean")) return FUN_SOUND_DEEP_SWELL;
    if (!strcasecmp(name, "hearth")) return FUN_SOUND_HEARTH_ALCOVE;
    if (!strcasecmp(name, "wind")) return FUN_SOUND_STRATOS_AIR;
    if (!strcasecmp(name, "chimes")) return FUN_SOUND_PORCELAIN;
    if (!strcasecmp(name, "night")) return FUN_SOUND_ORCHARD_DUSK;
    return FUN_SOUND_NONE;
}
