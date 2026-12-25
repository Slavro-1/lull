#include "lull/simulation_clock.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>

namespace lull {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDegToRad = kPi / 180.0;

float smoothExp(float cur, float target, float rate, double dt) {
    const float a = 1.0f - std::exp(-rate * static_cast<float>(dt));
    return cur + (target - cur) * std::clamp(a, 0.0f, 1.0f);
}

void computeAstronomy(double latDeg, double lonDeg, const std::tm &utcTm,
                      float &sunElevOut, float &moonPhaseOut, float &siderealOut,
                      float &seasonFracOut, float &lunarTideOut) {
    // Days since J2000.0 (2000-01-01 12:00 UTC)
    int y = utcTm.tm_year + 1900;
    int m = utcTm.tm_mon + 1;
    int d = utcTm.tm_mday;
    double hr = utcTm.tm_hour + utcTm.tm_min / 60.0 + utcTm.tm_sec / 3600.0;

    if (m <= 2) {
        y -= 1;
        m += 12;
    }
    int A = y / 100;
    int B = 2 - A + A / 4;
    double jd = std::floor(365.25 * (y + 4716)) + std::floor(30.6001 * (m + 1)) + d + hr / 24.0 + B - 1524.5;
    double n = jd - 2451545.0;

    // Mean longitude & anomaly of the Sun
    double L = std::fmod(280.460 + 0.9856474 * n, 360.0);
    if (L < 0.0) L += 360.0;
    double g = std::fmod(357.528 + 0.9856003 * n, 360.0) * kDegToRad;
    double lambda = (L + 1.915 * std::sin(g) + 0.020 * std::sin(2.0 * g)) * kDegToRad;
    double eps = 23.439 * kDegToRad;

    double sinDec = std::sin(eps) * std::sin(lambda);
    double dec = std::asin(std::clamp(sinDec, -1.0, 1.0));
    double ra = std::atan2(std::cos(eps) * std::sin(lambda), std::cos(lambda));

    // Local sidereal time
    double gmstDeg = std::fmod(280.46061837 + 360.98564736629 * n, 360.0);
    if (gmstDeg < 0.0) gmstDeg += 360.0;
    double lstRad = std::fmod(gmstDeg + lonDeg + 360.0, 360.0) * kDegToRad;
    double ha = lstRad - ra;

    double latRad = latDeg * kDegToRad;
    double sinAlt = std::sin(latRad) * std::sin(dec) + std::cos(latRad) * std::cos(dec) * std::cos(ha);
    double alt = std::asin(std::clamp(sinAlt, -1.0, 1.0));
    sunElevOut = static_cast<float>(std::clamp(alt / (0.5 * kPi), -1.0, 1.0));

    // Lunar synodic phase (29.53058867 days from known new moon J2000+5.76d)
    double synodic = std::fmod((n - 5.76) / 29.53058867, 1.0);
    if (synodic < 0.0) synodic += 1.0;
    moonPhaseOut = static_cast<float>(synodic);
    siderealOut = static_cast<float>(lstRad);
    seasonFracOut = static_cast<float>(std::clamp(utcTm.tm_yday / 365.25, 0.0, 1.0));
    lunarTideOut = static_cast<float>(std::cos(2.0 * kPi * (hr / 12.4206 - synodic)));
}

} // namespace

void SimulationClock::setLocation(double latDeg, double lonDeg) {
    if (std::abs(latDeg) > 1e-4 || std::abs(lonDeg) > 1e-4) {
        m_latDeg = std::clamp(latDeg, -89.9, 89.9);
        m_lonDeg = std::clamp(lonDeg, -180.0, 180.0);
        m_hasCustomLocation = true;
    } else {
        m_hasCustomLocation = false;
    }
}

void SimulationClock::setPointer(float u, float v) {
    m_pointerU = std::clamp(u, 0.0f, 1.0f);
    m_pointerV = std::clamp(v, 0.0f, 1.0f);
    m_stillness = std::max(0.0f, m_stillness - 0.35f);
}

void SimulationClock::triggerTouch(float u, float v, float strength, bool down) {
    m_touchU = std::clamp(u, 0.0f, 1.0f);
    m_touchV = std::clamp(v, 0.0f, 1.0f);
    m_touchDown = down;
    if (down) {
        m_touchEnergy = std::clamp(std::max(m_touchEnergy, strength), 0.0f, 1.0f);
        m_touchRadius = 0.02f;
        m_stillness = 0.0f;
    }
}

void SimulationClock::resetElapsed() {
    m_elapsed = 0.0;
    m_frameIndex = 0;
}

void SimulationClock::step(double dtSec,
                           const WorldManifest &world,
                           const LookSettings &look,
                           const SceneTuning &tuning,
                           const AudioSnapshot &audio,
                           const LiveExternalState &live,
                           bool hasAlbumArt) {
    const double dt = std::clamp(dtSec, 0.0005, 0.1);
    const float speed = std::clamp(tuning.speed, 0.1f, 3.0f);
    const double scaledDt = dt * static_cast<double>(speed);
    m_elapsed += scaledDt;
    ++m_frameIndex;

    // Smooth parallax & stillness
    const float targetPx = (m_pointerU - 0.5f) * 2.0f;
    const float targetPy = (m_pointerV - 0.5f) * 2.0f;
    m_parallaxX = smoothExp(m_parallaxX, targetPx, 4.5f, dt);
    m_parallaxY = smoothExp(m_parallaxY, targetPy, 4.5f, dt);
    m_stillness = std::min(1.0f, m_stillness + static_cast<float>(dt) * 0.035f);

    // Touch ripple spring decay
    if (tuning.touchCanvas) {
        if (m_touchDown) {
            m_touchRadius = std::min(0.65f, m_touchRadius + static_cast<float>(dt) * 0.28f);
        } else if (m_touchEnergy > 0.001f) {
            m_touchRadius += static_cast<float>(dt) * 0.42f;
            m_touchEnergy *= std::exp(-static_cast<float>(dt) * 2.4f);
            if (m_touchEnergy < 0.001f) m_touchEnergy = 0.0f;
        }
    } else {
        m_touchEnergy = 0.0f;
    }

    // Wall-clock local & UTC time
    const auto nowSys = std::chrono::system_clock::now();
    const std::time_t nowT = std::chrono::system_clock::to_time_t(nowSys);
    const auto subSec = std::chrono::duration<double>(
        nowSys.time_since_epoch() - std::chrono::seconds(nowT)).count();

    std::tm localTm{};
    std::tm utcTm{};
#ifdef _WIN32
    localtime_s(&localTm, &nowT);
    gmtime_s(&utcTm, &nowT);
#else
    localtime_r(&nowT, &localTm);
    gmtime_r(&nowT, &utcTm);
#endif

    const float sec = static_cast<float>(localTm.tm_sec + std::clamp(subSec, 0.0, 0.999));
    const float minute = static_cast<float>(localTm.tm_min);
    const int hour24 = localTm.tm_hour;
    const bool isPm = hour24 >= 12;
    int hour12 = hour24 % 12;
    if (hour12 == 0) hour12 = 12;
    const float displayHour = look.clock24h ? static_cast<float>(hour24) : static_cast<float>(hour12);
    const float dayFrac = (hour24 * 3600.0f + minute * 60.0f + sec) / 86400.0f;

    double effLat = m_latDeg;
    double effLon = m_lonDeg;
    if (!m_hasCustomLocation) {
        // Derive approximate solar longitude from the machine's local timezone offset
        // so daytime is ALWAYS daytime and night is ALWAYS night, even 100% offline.
        const double localHr = localTm.tm_hour + localTm.tm_min / 60.0;
        const double utcHr = utcTm.tm_hour + utcTm.tm_min / 60.0;
        double offsetHr = localHr - utcHr;
        if (offsetHr > 14.0) offsetHr -= 24.0;
        if (offsetHr < -12.0) offsetHr += 24.0;
        effLat = 32.0;
        effLon = std::clamp(offsetHr * 15.0, -180.0, 180.0);
    }

    float sunElev = 0.0f, moonPhase = 0.5f, sidereal = 0.0f, seasonFrac = 0.0f, lunarTide = 0.0f;
    computeAstronomy(effLat, effLon, utcTm, sunElev, moonPhase, sidereal, seasonFrac, lunarTide);
    if (tuning.sunOverride) {
        sunElev = std::clamp(tuning.sunVal, -1.0f, 1.0f);
    }
    const float nightDepth = std::clamp((-sunElev + 0.08f) / 0.36f, 0.0f, 1.0f);

    // Amber Watch comfort filter (2400K candlelight after dusk)
    float targetAmber = 0.0f;
    if (look.amberMode == AmberMode::On) targetAmber = 1.0f;
    else if (look.amberMode == AmberMode::Auto) {
        if (hour24 >= 22 || hour24 < 6) targetAmber = 0.82f;
        else if (hour24 >= 20) targetAmber = 0.35f;
        else targetAmber = 0.0f;
    }
    m_amberSmooth = smoothExp(m_amberSmooth, targetAmber, 2.2f, dt);

    // Room-light auto-calibration (-1 dark night .. +1 bright noon)
    const float targetRoom = look.roomLightAuto ? std::clamp(sunElev * 1.4f, -1.0f, 1.0f) : 0.0f;
    m_roomLightSmooth = smoothExp(m_roomLightSmooth, targetRoom, 1.6f, dt);

    // Vinyl mood harmonic album-art infusion
    const float targetVinyl = (look.vinylMood && live.mediaPlaying) ? 1.0f : 0.0f;
    m_vinylMoodSmooth = smoothExp(m_vinylMoodSmooth, targetVinyl, 2.5f, dt);

    // Fill GlobalsUniform (std140)
    m_globals.resTime[2] = static_cast<float>(m_elapsed);
    m_globals.resTime[3] = static_cast<float>(scaledDt);

    m_globals.mouse[0] = m_pointerU;
    m_globals.mouse[1] = m_pointerV;
    m_globals.mouse[2] = m_parallaxX;
    m_globals.mouse[3] = m_parallaxY;

    m_globals.audio[0] = audio.bass;
    m_globals.audio[1] = audio.mid;
    m_globals.audio[2] = audio.treble;
    m_globals.audio[3] = audio.beat;

    m_globals.audioMeta[0] = audio.energy;
    m_globals.audioMeta[1] = audio.active ? 1.0f : 0.0f;
    m_globals.audioMeta[2] = tuning.audioGain;
    m_globals.audioMeta[3] = speed;

    m_globals.clock[0] = displayHour;
    m_globals.clock[1] = minute;
    m_globals.clock[2] = sec;
    m_globals.clock[3] = dayFrac;

    m_globals.astro[0] = sunElev;
    m_globals.astro[1] = moonPhase;
    m_globals.astro[2] = sidereal;
    m_globals.astro[3] = tuning.weatherEnabled && live.weatherValid
                             ? static_cast<float>(live.weatherKind)
                             : 0.0f;

    m_globals.weather[0] = tuning.weatherEnabled && live.weatherValid ? live.weatherPrecip : 0.0f;
    m_globals.weather[1] = tuning.weatherEnabled && live.weatherValid
                               ? std::clamp(live.weatherWindKmh / 60.0f, 0.0f, 1.0f)
                               : 0.0f;
    m_globals.weather[2] = tuning.weatherEnabled && live.weatherValid ? live.weatherTempC : 20.0f;
    m_globals.weather[3] = (tuning.weatherEnabled && live.weatherValid) ? 1.0f : 0.0f;

    for (int i = 0; i < 4; ++i) {
        m_globals.param0[i] = (i < static_cast<int>(world.params.size()))
                                  ? world.params[static_cast<size_t>(i)].value
                                  : 0.5f;
        m_globals.param1[i] = (i + 4 < static_cast<int>(world.params.size()))
                                  ? world.params[static_cast<size_t>(i + 4)].value
                                  : 0.5f;
    }

    m_globals.flags[0] = static_cast<float>(m_frameIndex);
    m_globals.flags[1] = hasAlbumArt ? 1.0f : 0.0f;
    m_globals.flags[2] = world.bloomIntensity * tuning.bloomMul;
    m_globals.flags[3] = 0.0f;

    m_globals.life[0] = m_stillness;
    m_globals.life[1] = lunarTide;
    m_globals.life[2] = seasonFrac;
    m_globals.life[3] = nightDepth;

    m_globals.touch[0] = m_touchU;
    m_globals.touch[1] = m_touchV;
    m_globals.touch[2] = m_touchRadius;
    m_globals.touch[3] = tuning.touchCanvas ? m_touchEnergy : 0.0f;

    m_globals.cosmos[0] = live.cosmosValid ? live.kpNorm : 0.0f;
    m_globals.cosmos[1] = live.cosmosValid ? live.solarBz : 0.0f;
    m_globals.cosmos[2] = live.cosmosValid ? live.issProx : 0.0f;
    m_globals.cosmos[3] = live.cosmosValid ? live.meteorPeak : 0.0f;

    m_globals.date[0] = static_cast<float>(localTm.tm_year + 1900);
    m_globals.date[1] = static_cast<float>(localTm.tm_mon + 1);
    m_globals.date[2] = static_cast<float>(localTm.tm_mday);
    m_globals.date[3] = static_cast<float>(localTm.tm_wday);

    float clockModeFloat = 0.0f;
    if (look.showClock && !look.zenMode) {
        if (look.clockMode == ClockMode::Builtin) clockModeFloat = 1.0f;
        else if (look.clockMode == ClockMode::Classic) clockModeFloat = 2.0f;
    }
    m_globals.clockMeta[0] = clockModeFloat;
    m_globals.clockMeta[1] = isPm ? 1.0f : 0.0f;
    m_globals.clockMeta[2] = look.clock24h ? 1.0f : 0.0f;
    m_globals.clockMeta[3] = look.clockSubtle ? 1.0f : 0.0f;
}

void SimulationClock::setPassResolutionAndIndex(float w, float h, int passIndex) {
    m_globals.resTime[0] = w;
    m_globals.resTime[1] = h;
    m_globals.flags[3] = static_cast<float>(passIndex);
}

} // namespace lull
