#include "system_info.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <float.h>
#include <limits.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define RAD (3.14159265358979323846 / 180.0)

static const char *user_dir(char *buf, int len, const char *var, const char *fallback)
{
    if (!buf || len <= 0) return NULL;
    const char *base = getenv(var), *suffix = "/lull";
    if (!base || *base != '/') {
        base = getenv("HOME");
        suffix = fallback;
    }
    int n = base && *base ? snprintf(buf, len, "%s%s", base, suffix) : -1;
    if (n >= 0 && n < len) return buf;
    *buf = 0;
    return NULL;
}

const char *fun_sys_cache_dir(char *buf, int len)
{
    return user_dir(buf, len, "XDG_CACHE_HOME", "/.cache/lull");
}

const char *fun_sys_config_dir(char *buf, int len)
{
    return user_dir(buf, len, "XDG_CONFIG_HOME", "/.config/lull");
}

static double wrap(double x, double period)
{
    return x - period * floor(x / period);
}

static void sky(FunLiveState *s, double seconds, double latitude, double longitude)
{
    time_t epoch = (time_t)seconds;
    struct tm local = {0};
    localtime_r(&epoch, &local);
    s->year = 1900 + local.tm_year;
    s->month = 1 + local.tm_mon;
    s->day = local.tm_mday;
    s->weekday = local.tm_wday;
    s->hour = local.tm_hour;
    s->minute = local.tm_min;
    s->second = local.tm_sec;
    double local_hours = local.tm_hour + local.tm_min / 60.0 + local.tm_sec / 3600.0;
    s->day_fraction = local_hours / 24;
    double utc_hours = wrap(seconds, 86400) / 3600;
    if ((!latitude && !longitude) || !isfinite(latitude) || !isfinite(longitude)) {
        latitude = 40.7;
        /* With no location, use the local clock's meridian. */
        longitude = 15 * (local_hours - utc_hours);
    }
    double d = seconds / 86400.0 - 10957.5; /* days from J2000 noon */
    double t = d / 36525.0;
    double L = wrap(280.46646 + t*(36000.76983 + .0003032*t), 360)*RAD;
    double M = wrap(357.52911 + t*(35999.05029 - .0001537*t), 360)*RAD;
    double ecc = .016708634 - t*(.000042037 + .0000001267*t);
    double center = (1.914602-t*(.004817+.000014*t))*sin(M)
                  + (.019993-.000101*t)*sin(2*M) + .000289*sin(3*M);
    double omega = (125.04 - 1934.136*t)*RAD;
    double lambda = L + (center - .00569 - .00478*sin(omega))*RAD;
    double obliq = (23 + (26 + (21.448-t*(46.815+t*(.00059-.001813*t)))/60)/60
                    + .00256*cos(omega))*RAD;
    double decl = asin(sin(obliq)*sin(lambda));
    double y = pow(tan(obliq/2), 2);
    double eq = y*sin(2*L) - 2*ecc*sin(M) + 4*ecc*y*sin(M)*cos(2*L)
              - .5*y*y*sin(4*L) - 1.25*ecc*ecc*sin(2*M);
    double hour_angle = (utc_hours*15 + longitude - 180)*RAD + eq;
    double lat = fmax(-90, fmin(90, latitude))*RAD;
    double sine = sin(lat)*sin(decl) + cos(lat)*cos(decl)*cos(hour_angle);
    s->sun_elevation = asin(fmax(-1, fmin(1, sine))) / (90*RAD);
    s->moon_phase = fmin(nextafterf(1,0), wrap((seconds - 947182440.0)/(86400*29.530588853), 1));
    s->sidereal_rad = fmin(nextafterf((float)(360*RAD),0),
        wrap(280.46061837 + 360.98564736629*d + t*t*(.000387933-t/38710000) + longitude, 360)*RAD);
    /* Astronomical M2 semi-diurnal lunar tide (12.4206h period) with spring/neap solar modulation */
    double m2_phase = wrap((seconds - 947182440.0) / 44714.16, 1.0) * 6.28318530718;
    double spring_neap = 0.78 + 0.22 * cos(s->moon_phase * 12.5663706144);
    s->lunar_tide = (float)(sin(m2_phase) * spring_neap);
    s->season_frac = (float)fmax(0.0, fmin(1.0, (double)local.tm_yday / 365.25));
    /* Smooth twilight-to-midnight depth [0=daylight, 1=deep night] */
    double nd = (0.08 - s->sun_elevation) / 0.30;
    nd = fmax(0.0, fmin(1.0, nd));
    s->night_depth = (float)(nd * nd * (3.0 - 2.0 * nd));
    /* When no hardware IIO ALS is present, populate room_lux_norm from the live solar curve */
    if (!s->has_als_sensor) {
        s->room_lux_norm = (float)fmax(0.0, fmin(1.0, (s->sun_elevation + 0.4) / 1.15));
    }
    /* Deterministic astronomical meteor-shower activity baseline when live bridge is offline */
    if (!s->cosmos_valid) {
        static const struct { double peak_doy, width, zhr; } showers[] = {
            {  3.0, 2.5, 1.00 }, /* Quadrantids */
            {112.0, 3.0, 0.35 }, /* Lyrids */
            {126.0, 4.5, 0.55 }, /* Eta Aquariids */
            {224.0, 5.5, 0.95 }, /* Perseids */
            {294.0, 4.5, 0.40 }, /* Orionids */
            {321.0, 3.0, 0.30 }, /* Leonids */
            {348.0, 4.5, 1.00 }, /* Geminids */
            {356.0, 3.0, 0.25 }, /* Ursids */
        };
        double doy = (double)local.tm_yday + local_hours / 24.0;
        double peak = 0.0;
        for (size_t i = 0; i < sizeof showers / sizeof showers[0]; ++i) {
            double diff = fabs(doy - showers[i].peak_doy);
            if (diff > 182.625) diff = 365.25 - diff;
            double v = showers[i].zhr * exp(-0.5 * (diff / showers[i].width) * (diff / showers[i].width));
            if (v > peak) peak = v;
        }
        s->meteor_peak = (float)fmax(0.0, fmin(1.0, peak));
        if (!s->cosmos_status[0]) snprintf(s->cosmos_status, sizeof s->cosmos_status, "offline");
    }
}

static bool attribute(const char *dir, const char *entry, const char *name, char value[128])
{
    char path[512];
    if (snprintf(path,sizeof path,"%s/%s/%s",dir,entry,name) >= (int)sizeof path) return false;
    FILE *f = fopen(path,"r");
    if (!f) return false;
    bool ok = fgets(value,128,f) != NULL;
    fclose(f);
    if (ok) value[strcspn(value,"\r\n")] = 0;
    return ok;
}

static bool integer(const char *v, long *out)
{
    char *end;
    errno = 0;
    *out = strtol(v,&end,10);
    return !errno && end != v && !*end;
}

static void sensors(FunLiveState *s)
{
    const char *power = "/sys/class/power_supply", *thermal = "/sys/class/thermal";
    DIR *dir = opendir(power);
    struct dirent *e;
    char v[128];
    int batteries = 0, count = 0, total = 0;
    bool online = false, discharging = false, has_ac = false;
    while (dir && (e = readdir(dir))) {
        if (attribute(power,e->d_name,"scope",v) && !strcmp(v,"Device")) continue;
        if (!attribute(power,e->d_name,"type",v)) continue;
        if (!strcmp(v,"Battery")) {
            if (attribute(power,e->d_name,"present",v) && !strcmp(v,"0")) continue;
            batteries++;
            long n;
            if (attribute(power,e->d_name,"capacity",v) && integer(v,&n) && n >= 0 && n <= 100) {
                total += (int)n;
                count++;
            }
            if (attribute(power,e->d_name,"status",v) && !strcmp(v,"Discharging")) discharging = true;
        } else if (attribute(power,e->d_name,"online",v)) {
            has_ac = true;
            if (!strcmp(v,"1")) online = true;
        }
    }
    if (dir) closedir(dir);
    s->battery_pct = count ? total/count : -1;
    s->on_battery = batteries && !online && (has_ac || discharging);

    dir = opendir(thermal);
    int priority = 0;
    s->cpu_temp_c = 0;
    while (dir && (e = readdir(dir))) {
        if (strncmp(e->d_name,"thermal_zone",12) || !attribute(thermal,e->d_name,"type",v)) continue;
        int rank = strstr(v,"pkg_temp") || strstr(v,"cpu") || strstr(v,"CPU") ? 2 :
                   strstr(v,"soc") || strstr(v,"acpitz") ? 1 : 0;
        long n;
        if (!rank || rank < priority || !attribute(thermal,e->d_name,"temp",v) ||
            !integer(v,&n) || n < -40000 || n > 150000) continue;
        if (rank > priority || n*.001 > s->cpu_temp_c) s->cpu_temp_c = n*.001;
        priority = rank;
    }
    if (dir) closedir(dir);

    /* Read real laptop fan tachometers (e.g. HP hwmon fan1_input / fan2_input) in <0.02ms */
    s->fan_rpm = 0;
    dir = opendir("/sys/class/hwmon");
    while (dir && (e = readdir(dir))) {
        if (e->d_name[0] == '.') continue;
        for (int fidx = 1; fidx <= 4; ++fidx) {
            char fname[32];
            snprintf(fname, sizeof fname, "fan%d_input", fidx);
            long rpm = 0;
            if (attribute("/sys/class/hwmon", e->d_name, fname, v) && integer(v, &rpm) && rpm > s->fan_rpm && rpm < 20000) {
                s->fan_rpm = (int)rpm;
            }
        }
    }
    if (dir) closedir(dir);

    /* Read Linux IIO ambient light sensor if present (zero overhead if absent) */
    s->has_als_sensor = false;
    dir = opendir("/sys/bus/iio/devices");
    while (dir && (e = readdir(dir))) {
        if (e->d_name[0] == '.') continue;
        if (attribute("/sys/bus/iio/devices", e->d_name, "in_illuminance_input", v) ||
            attribute("/sys/bus/iio/devices", e->d_name, "in_illuminance_raw", v)) {
            char *end = NULL;
            errno = 0;
            double raw = strtod(v, &end);
            if (!errno && end != v && isfinite(raw) && raw >= 0.0) {
                s->has_als_sensor = true;
                /* Log-perceptual lux curve: 0 lux -> 0.0, ~60 lux -> 0.5, ~600+ lux -> 1.0 */
                s->room_lux_norm = (float)fmin(1.0, fmax(0.0, log1p(raw) / log1p(600.0)));
                break;
            }
        }
    }
    if (dir) closedir(dir);
}

static const char *spaces(const char *p)
{
    while (*p && strchr(" \t\r\n", *p)) ++p;
    return p;
}

static int hex4(const char **cursor)
{
    int n = 0;
    for (int i = 0; i < 4; ++i) {
        unsigned char c = **cursor;
        if (!isxdigit(c)) return -1;
        n = n*16 + (isdigit(c) ? c-'0' : tolower(c)-'a'+10);
        (*cursor)++;
    }
    return n;
}

/* Consume the whole JSON string even when the destination is full. */
static bool string_value(const char **cursor, char *out, size_t size)
{
    const char *p = *cursor;
    if (*p++ != '"') return false;
    size_t used = 0;
    bool full = false;
    while (*p != '"') {
        unsigned char bytes[4], c = *p++;
        size_t n = 1;
        if (c < 32) return false;
        bytes[0] = c;
        if (c == '\\') {
            c = *p++;
            const char *esc = "\"\\/bfnrt";
            const char *pos = c ? strchr(esc,c) : NULL;
            if (pos) bytes[0] = "\"\\/\b\f\n\r\t"[pos-esc];
            else if (c == 'u') {
                int cp = hex4(&p);
                if (cp >= 0xd800 && cp <= 0xdbff) {
                    if (strncmp(p,"\\u",2)) return false;
                    p += 2;
                    int low = hex4(&p);
                    if (low < 0xdc00 || low > 0xdfff) return false;
                    cp = 0x10000 + ((cp-0xd800)<<10) + low-0xdc00;
                }
                if (cp < 0 || (cp >= 0xdc00 && cp <= 0xdfff)) return false;
                n = cp < 128 ? 1 : cp < 2048 ? 2 : cp < 65536 ? 3 : 4;
                for (size_t j=n-1; j; --j) {
                    bytes[j] = 128 | (cp & 63);
                    cp >>= 6;
                }
                bytes[0] = cp | (n==1 ? 0 : n==2 ? 192 : n==3 ? 224 : 240);
            } else return false;
        } else if (c >= 128) {
            n = c >= 0xc2 && c <= 0xdf ? 2 : c >= 0xe0 && c <= 0xef ? 3 :
                c >= 0xf0 && c <= 0xf4 ? 4 : 0;
            if (!n) return false;
            for (size_t j=1; j<n; ++j) {
                if (((unsigned char)*p & 192) != 128) return false;
                bytes[j] = *p++;
            }
        }
        if (n >= size-used || !bytes[0]) full = true;
        if (!full) { memcpy(out+used,bytes,n); used += n; }
    }
    out[used] = 0;
    *cursor = p+1;
    return true;
}

static bool number_value(const char **cursor, double *value)
{
    const char *start = *cursor, *p = start;
    if (*p == '-') ++p;
    if (*p == '0') ++p;
    else {
        if (*p < '1' || *p > '9') return false;
        while (isdigit((unsigned char)*p)) ++p;
    }
    if (*p == '.') {
        ++p;
        if (!isdigit((unsigned char)*p)) return false;
        while (isdigit((unsigned char)*p)) ++p;
    }
    if (*p == 'e' || *p == 'E') {
        ++p;
        if (*p == '+' || *p == '-') ++p;
        if (!isdigit((unsigned char)*p)) return false;
        while (isdigit((unsigned char)*p)) ++p;
    }
    char *end;
    *value = strtod(start,&end);
    if (end != p || !isfinite(*value)) return false;
    *cursor = p;
    return true;
}

#define FIELD(name) {#name, offsetof(FunLiveState,name), sizeof(((FunLiveState *)0)->name)}
static const struct { const char *key; size_t at, size; } strings[] = {
    FIELD(weather_label), FIELD(weather_city), FIELD(media_title), FIELD(media_artist),
    FIELD(media_player), FIELD(media_art_path), FIELD(idle_warning), FIELD(cosmos_label),
    FIELD(cosmos_status)
};

static bool parse_state(const char *p, FunLiveState *s)
{
    p = spaces(p);
    if (*p++ != '{') return false;
    p = spaces(p);
    if (*p == '}') return !*spaces(p+1);
    for (;;) {
        char key[64], scratch[64];
        if (!string_value(&p,key,sizeof key)) return false;
        p = spaces(p);
        if (*p++ != ':') return false;
        p = spaces(p);
        if (*p == '"') {
            char *dst = scratch;
            size_t size = sizeof scratch;
            for (size_t i=0; i<sizeof strings/sizeof strings[0]; ++i)
                if (!strcmp(key,strings[i].key)) {
                    dst = (char *)s + strings[i].at;
                    size = strings[i].size;
                    break;
                }
            if (!string_value(&p,dst,size)) return false;
            if (!strcmp(key,"weather_kind")) {
                const char *kinds[] = {"clear","cloudy","rain","snow","fog","storm"};
                for (int i=0;i<6;++i) if (!strcmp(dst,kinds[i])) s->weather_kind = (FunWeatherKind)i;
            }
        } else if (!strncmp(p,"null",4)) p += 4;
        else if (!strncmp(p,"true",4) || !strncmp(p,"false",5)) {
            bool b = *p == 't';
            p += b ? 4 : 5;
            if (!strcmp(key,"weather_valid")) s->weather_valid = b;
            if (!strcmp(key,"media_active")) s->media_active = b;
            if (!strcmp(key,"media_playing")) s->media_playing = b;
            if (!strcmp(key,"media_can_prev")) s->media_can_prev = b;
            if (!strcmp(key,"media_can_next")) s->media_can_next = b;
            if (!strcmp(key,"idle_enabled")) s->idle_enabled = b;
            if (!strcmp(key,"ambient_active")) s->ambient_active = b;
            if (!strcmp(key,"idle_charging_only")) s->idle_charging_only = b;
            if (!strcmp(key,"cosmos_valid")) s->cosmos_valid = b;
        } else {
            const char *start = p;
            double n;
            if (!number_value(&p,&n)) return false;
            if (!strcmp(key,"media_art_mtime")) {
                char *end;
                errno = 0;
                unsigned long long stamp = strtoull(start,&end,10);
                if (!errno && end == p && *start != '-') s->media_art_mtime = stamp;
            } else if (!strcmp(key,"weather_precip")) s->weather_precip = fmin(1,fmax(0,n));
            else if (!strcmp(key,"media_progress")) s->media_progress = (float)fmin(1.0, fmax(0.0, n));
            else if (!strcmp(key,"media_accent_r")) s->media_accent[0] = (float)fmin(1.0, fmax(0.0, n));
            else if (!strcmp(key,"media_accent_g")) s->media_accent[1] = (float)fmin(1.0, fmax(0.0, n));
            else if (!strcmp(key,"media_accent_b")) s->media_accent[2] = (float)fmin(1.0, fmax(0.0, n));
            else if (!strcmp(key,"gpu_temp_c") && fabs(n) <= 200.0) s->gpu_temp_c = (float)n;
            else if (!strcmp(key,"gpu_power_w") && n >= 0.0 && n <= 1000.0) s->gpu_power_w = (float)n;
            else if (!strcmp(key,"idle_minutes") && n >= 0.0 && n <= 100000.0) s->idle_minutes = (int)n;
            else if (!strcmp(key,"idle_paused_min") && n >= -1.0 && n == trunc(n) && n <= 100000.0) s->idle_paused_min = (int)n;
            else if (!strcmp(key,"cosmos_updated_at") && n >= 0.0 && n < 4e12) s->cosmos_updated_at = (int64_t)n;
            else if (!strcmp(key,"kp_index")) s->kp_index = (float)fmin(9.0, fmax(0.0, n));
            else if (!strcmp(key,"kp_norm")) s->kp_norm = (float)fmin(1.0, fmax(0.0, n));
            else if (!strcmp(key,"solar_bz")) s->solar_bz = (float)fmin(1.0, fmax(-1.0, n));
            else if (!strcmp(key,"iss_prox")) s->iss_prox = (float)fmin(1.0, fmax(0.0, n));
            else if (!strcmp(key,"meteor_peak")) s->meteor_peak = (float)fmin(1.0, fmax(0.0, n));
            else if (fabs(n) <= FLT_MAX) {
                if (!strcmp(key,"weather_temp_c")) s->weather_temp_c = (float)n;
                if (!strcmp(key,"weather_wind_kmh")) s->weather_wind_kmh = (float)n;
            }
        }
        p = spaces(p);
        if (*p == '}') return !*spaces(p+1);
        if (*p++ != ',') return false;
        p = spaces(p);
    }
}

static _Thread_local struct {
    FunLiveState state;
    struct stat version;
    bool loaded, started;
    double next_live, next_sensors;
} cache;

static void copy_live(FunLiveState *dst, const FunLiveState *src)
{
    size_t at = offsetof(FunLiveState,weather_valid);
    memcpy((char *)dst+at,(const char *)src+at,offsetof(FunLiveState,burnin_dx)-at);
}

static void live_file(void)
{
    char dir[PATH_MAX], path[PATH_MAX];
    if (!fun_sys_cache_dir(dir,sizeof dir) ||
        snprintf(path,sizeof path,"%s/live_state.json",dir) >= (int)sizeof path) return;
    struct stat st;
    if (stat(path,&st)) {
        if (errno == ENOENT) {
            copy_live(&cache.state,&(FunLiveState){0});
            cache.loaded = false;
        }
        return;
    }
    struct stat *last = &cache.version;
    if (cache.loaded && st.st_dev == last->st_dev && st.st_ino == last->st_ino &&
        st.st_size == last->st_size && st.st_mtim.tv_sec == last->st_mtim.tv_sec &&
        st.st_mtim.tv_nsec == last->st_mtim.tv_nsec) return;
    if (!S_ISREG(st.st_mode) || st.st_size <= 0 || st.st_size > 1024*1024) return;
    FILE *f = fopen(path,"rb");
    if (!f) return;
    size_t n = (size_t)st.st_size;
    char *buf = malloc(n+1);
    if (buf && fread(buf,1,n,f)==n && fgetc(f)==EOF && !ferror(f) && !memchr(buf,0,n)) {
        buf[n] = 0;
        FunLiveState next = {0};
        if (parse_state(buf,&next)) {
            copy_live(&cache.state,&next);
            cache.loaded = true;
            cache.version = st;
        }
    }
    free(buf);
    fclose(f);
}

void fun_sys_update(FunLiveState *s, double elapsed, double lat, double lon)
{
    if (!s) return;
    struct timespec clock;
    clock_gettime(CLOCK_MONOTONIC,&clock);
    double now = clock.tv_sec + clock.tv_nsec*1e-9;
    if (!cache.started || now >= cache.next_live) {
        live_file();
        cache.next_live = now+1;
    }
    if (!cache.started || now >= cache.next_sensors) {
        sensors(&cache.state);
        cache.next_sensors = now+3;
    }
    cache.started = true;
    *s = cache.state;
    clock_gettime(CLOCK_REALTIME,&clock);
    sky(s,clock.tv_sec + clock.tv_nsec*1e-9,lat,lon);
    s->burnin_dx = 4.5*sin(elapsed*(360*RAD/181));
    s->burnin_dy = 4.5*sin(elapsed*(360*RAD/157)+0.7);
}

void fun_sys_init(FunLiveState *s, double lat, double lon)
{
    memset(&cache,0,sizeof cache);
    fun_sys_update(s,0,lat,lon);
}

static void spawn_detached(char *const argv[])
{
    pid_t pid = fork();
    if (pid == 0) {
        pid_t grand = fork();
        if (grand == 0) {
            int devnull = open("/dev/null", O_RDWR);
            if (devnull >= 0) {
                dup2(devnull, 0);
                dup2(devnull, 1);
                dup2(devnull, 2);
                if (devnull > 2) close(devnull);
            }
            execvp(argv[0], argv);
            _exit(127);
        }
        _exit(0);
    } else if (pid > 0) {
        int st = 0;
        waitpid(pid, &st, 0);
    }
}

void fun_sys_media_command(const char *action, const char *preferred_player)
{
    if (!action || !*action) return;
    if (strcmp(action, "previous") != 0 && strcmp(action, "play-pause") != 0 && strcmp(action, "next") != 0) {
        return;
    }
    if (preferred_player && *preferred_player) {
        char *argv[] = { "playerctl", "-p", (char *)preferred_player, (char *)action, NULL };
        spawn_detached(argv);
    } else {
        char *argv[] = { "playerctl", (char *)action, NULL };
        spawn_detached(argv);
    }
}

void fun_sys_idle_caffeine(int pause_minutes)
{
    if (pause_minutes != 0) {
        char mbuf[16] = "forever";
        if (pause_minutes > 0) snprintf(mbuf, sizeof mbuf, "%d", pause_minutes);
        char *argv[] = { "lull-idle", "--pause", mbuf, NULL };
        spawn_detached(argv);
    } else {
        char *argv[] = { "lull-idle", "--resume", NULL };
        spawn_detached(argv);
    }
}

void fun_sys_idle_autostart(void)
{
    char *argv[] = { "lull-idle", "--autostart", NULL };
    spawn_detached(argv);
}
