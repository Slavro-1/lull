#include "LiveTelemetryService.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QUrl>
#include <QUrlQuery>

#include <algorithm>
#include <cmath>
#include <cstdlib>

#if defined(__linux__)
#include <dlfcn.h>
#endif

namespace {

constexpr qint64 kWeatherTtlMs = 3600LL * 1000LL;
constexpr qint64 kCosmosTtlMs = 300LL * 1000LL;
constexpr qint64 kGeoTtlMs = 86400LL * 1000LL;

int wmoToWeatherKind(int code) {
    if (code == 0 || code == 1) return 0; // clear
    if (code == 2 || code == 3 || code == 45 || code == 48) return 1; // clouds/fog
    if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82) || code >= 95) return 2; // rain/storm
    if ((code >= 71 && code <= 77) || code == 85 || code == 86) return 3; // snow
    return 0;
}

double haversineKm(double lat1, double lon1, double lat2, double lon2) {
    constexpr double kDeg = 3.14159265358979323846 / 180.0;
    const double dLat = (lat2 - lat1) * kDeg;
    const double dLon = (lon2 - lon1) * kDeg;
    const double a = std::sin(dLat * 0.5) * std::sin(dLat * 0.5) +
                     std::cos(lat1 * kDeg) * std::cos(lat2 * kDeg) *
                     std::sin(dLon * 0.5) * std::sin(dLon * 0.5);
    return 6371.0 * 2.0 * std::atan2(std::sqrt(a), std::sqrt(std::max(0.0, 1.0 - a)));
}

} // namespace

LiveTelemetryService::LiveTelemetryService(const QString &cacheDir, QObject *parent)
    : QObject(parent),
      m_cacheDir(cacheDir) {
    QDir().mkpath(m_cacheDir);
    m_offline = (qEnvironmentVariableIntValue("LULL_OFFLINE") != 0) ||
                (qEnvironmentVariableIntValue("LULL_QT_BRIDGE_NO_LIVE") != 0);

    m_hwTimer.setInterval(3000);
    connect(&m_hwTimer, &QTimer::timeout, this, &LiveTelemetryService::pollHardwareAndEmit);

    m_netTimer.setInterval(60000);
    connect(&m_netTimer, &QTimer::timeout, this, [this]() {
        refreshWeatherIfDue();
        refreshCosmosIfDue();
    });
}

LiveTelemetryService::~LiveTelemetryService() {
#if defined(__linux__)
    if (m_nvmlLib) {
        using ShutdownFn = int (*)();
        if (auto fn = reinterpret_cast<ShutdownFn>(::dlsym(m_nvmlLib, "nvmlShutdown"))) {
            fn();
        }
        ::dlclose(m_nvmlLib);
        m_nvmlLib = nullptr;
    }
#endif
}

void LiveTelemetryService::start() {
    loadCachedFiles();
    computeMeteorPeak();
    pollHardwareAndEmit();
    m_hwTimer.start();
    if (!m_offline) {
        m_netTimer.start();
        QTimer::singleShot(1200, this, [this]() {
            refreshWeatherIfDue();
            refreshCosmosIfDue();
        });
    }
}

void LiveTelemetryService::setPaused(bool paused) {
    if (paused) {
        m_hwTimer.stop();
    } else if (!m_hwTimer.isActive()) {
        pollHardwareAndEmit();
        m_hwTimer.start();
    }
}

void LiveTelemetryService::configure(bool weatherEnabled, double lat, double lon, const QString &city) {
    const bool changed = (m_weatherEnabled != weatherEnabled) ||
                         (std::abs(m_cfgLat - lat) > 1e-4) ||
                         (std::abs(m_cfgLon - lon) > 1e-4) ||
                         (m_cfgCity != city);
    m_weatherEnabled = weatherEnabled;
    m_cfgLat = lat;
    m_cfgLon = lon;
    m_cfgCity = city.trimmed();
    if (changed && !m_offline) {
        if (m_weatherEnabled) {
            m_lastWeatherMs = 0;
            refreshWeatherIfDue();
        }
    }
    emit telemetryUpdated(m_state, m_onBattery);
}

void LiveTelemetryService::clearManualLocation() {
    m_cfgLat = 0.0;
    m_cfgLon = 0.0;
    m_cfgCity.clear();
    m_lastGeoMs = 0;
    m_lastWeatherMs = 0;
    if (m_weatherEnabled && !m_offline) {
        fetchGeoThenWeather();
    }
}

void LiveTelemetryService::searchCity(const QString &cityName) {
    const QString clean = cityName.trimmed();
    if (clean.isEmpty()) {
        emit citySearchFailed(QStringLiteral("Enter a city name first"));
        return;
    }
    if (m_offline) {
        emit citySearchFailed(QStringLiteral("Offline mode is active"));
        return;
    }
    QUrl url(QStringLiteral("https://geocoding-api.open-meteo.com/v1/search"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("name"), clean);
    q.addQueryItem(QStringLiteral("count"), QStringLiteral("1"));
    q.addQueryItem(QStringLiteral("language"), QStringLiteral("en"));
    q.addQueryItem(QStringLiteral("format"), QStringLiteral("json"));
    url.setQuery(q);

    QNetworkRequest req(url);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(7000);
    QNetworkReply *reply = m_net.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, clean]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            emit citySearchFailed(QStringLiteral("Couldn't reach the location service"));
            return;
        }
        const QJsonArray results = QJsonDocument::fromJson(reply->read(256 * 1024))
                                       .object()
                                       .value(QStringLiteral("results"))
                                       .toArray();
        if (results.isEmpty()) {
            emit citySearchFailed(QStringLiteral("Couldn't find \"%1\" — try another city").arg(clean));
            return;
        }
        const QJsonObject top = results.first().toObject();
        const double lat = top.value(QStringLiteral("latitude")).toDouble(0.0);
        const double lon = top.value(QStringLiteral("longitude")).toDouble(0.0);
        QString label = top.value(QStringLiteral("name")).toString(clean);
        const QString country = top.value(QStringLiteral("country")).toString();
        if (!country.isEmpty()) label += QStringLiteral(", ") + country;

        m_cfgLat = lat;
        m_cfgLon = lon;
        m_cfgCity = label;
        m_weatherEnabled = true;
        m_lastWeatherMs = 0;
        emit locationResolved(lat, lon, label, true);
        fetchOpenMeteo(lat, lon);
    });
}

double LiveTelemetryService::effectiveLat() const {
    return (std::abs(m_cfgLat) > 1e-4 || std::abs(m_cfgLon) > 1e-4) ? m_cfgLat : m_geoLat;
}

double LiveTelemetryService::effectiveLon() const {
    return (std::abs(m_cfgLat) > 1e-4 || std::abs(m_cfgLon) > 1e-4) ? m_cfgLon : m_geoLon;
}

QString LiveTelemetryService::effectiveCity() const {
    if (!m_cfgCity.isEmpty()) return m_cfgCity;
    return m_geoCity;
}

QString LiveTelemetryService::weatherSummary() const {
    if (!m_weatherEnabled) {
        return QStringLiteral("Using your computer's local time for day & night");
    }
    if (m_weatherInFlight && !m_state.weatherValid) {
        return QStringLiteral("Checking local weather…");
    }
    if (!m_state.weatherValid) {
        return QStringLiteral("Waiting for weather update…");
    }
    const QString cond = (m_state.weatherKind == 2) ? QStringLiteral("Rain")
                       : (m_state.weatherKind == 3 ? QStringLiteral("Snow")
                       : (m_state.weatherKind == 1 ? QStringLiteral("Cloudy") : QStringLiteral("Clear")));
    const QString city = effectiveCity();
    const int tempC = static_cast<int>(std::lround(m_state.weatherTempC));
    if (!city.isEmpty()) {
        return QStringLiteral("Synced · %1 · %2°C · %3").arg(city).arg(tempC).arg(cond);
    }
    return QStringLiteral("Synced · %1°C · %2").arg(tempC).arg(cond);
}

void LiveTelemetryService::computeMeteorPeak() {
    // Major annual meteor showers: {dayOfYear, sigmaDays}
    static constexpr std::pair<double, double> kShowers[] = {
        {3.0, 1.5},   // Quadrantids
        {112.0, 2.0}, // Lyrids
        {126.0, 3.0}, // Eta Aquariids
        {224.0, 4.0}, // Perseids
        {294.0, 2.5}, // Orionids
        {321.0, 2.0}, // Leonids
        {348.0, 3.0}, // Geminids
        {356.0, 1.5}, // Ursids
    };
    const int doy = QDate::currentDate().dayOfYear();
    double peak = 0.0;
    for (const auto &[center, sigma] : kShowers) {
        double d = std::abs(static_cast<double>(doy) - center);
        d = std::min(d, 365.25 - d);
        const double g = std::exp(-0.5 * (d / sigma) * (d / sigma));
        peak = std::max(peak, g);
    }
    m_state.meteorPeak = static_cast<float>(std::clamp(peak, 0.0, 1.0));
}

void LiveTelemetryService::loadCachedFiles() {
    auto readObj = [&](const QString &name) -> QJsonObject {
        QFile f(m_cacheDir + QLatin1Char('/') + name);
        if (!f.open(QIODevice::ReadOnly)) return {};
        return QJsonDocument::fromJson(f.readAll()).object();
    };

    const QJsonObject geo = readObj(QStringLiteral("geo.json"));
    if (!geo.isEmpty()) {
        m_geoLat = geo.value(QStringLiteral("lat")).toDouble(0.0);
        m_geoLon = geo.value(QStringLiteral("lon")).toDouble(0.0);
        m_geoCity = geo.value(QStringLiteral("city")).toString();
        m_lastGeoMs = QFileInfo(m_cacheDir + QStringLiteral("/geo.json")).lastModified().toMSecsSinceEpoch();
    }

    const QJsonObject w = readObj(QStringLiteral("weather.json"));
    if (!w.isEmpty()) {
        m_state.weatherValid = w.value(QStringLiteral("weather_valid")).toBool(true);
        m_state.weatherTempC = static_cast<float>(w.value(QStringLiteral("weather_temp_c")).toDouble(20.0));
        m_state.weatherWindKmh = static_cast<float>(w.value(QStringLiteral("weather_wind_kmh")).toDouble(0.0));
        m_state.weatherPrecip = static_cast<float>(w.value(QStringLiteral("weather_precip")).toDouble(0.0));
        const QString wk = w.value(QStringLiteral("weather_kind")).toString();
        m_state.weatherKind = (wk == QStringLiteral("rain") || wk == QStringLiteral("storm")) ? 2
                            : (wk == QStringLiteral("snow") ? 3
                            : ((wk == QStringLiteral("cloudy") || wk == QStringLiteral("fog")) ? 1 : 0));
        m_lastWeatherMs = QFileInfo(m_cacheDir + QStringLiteral("/weather.json")).lastModified().toMSecsSinceEpoch();
    }

    const QJsonObject c = readObj(QStringLiteral("cosmos.json"));
    if (!c.isEmpty()) {
        m_state.cosmosValid = true;
        m_state.kpNorm = static_cast<float>(c.value(QStringLiteral("kp_norm")).toDouble(0.0));
        m_state.solarBz = static_cast<float>(c.value(QStringLiteral("solar_bz")).toDouble(0.0));
        m_state.issProx = static_cast<float>(c.value(QStringLiteral("iss_prox")).toDouble(0.0));
        m_lastCosmosMs = QFileInfo(m_cacheDir + QStringLiteral("/cosmos.json")).lastModified().toMSecsSinceEpoch();
    }
}

bool LiveTelemetryService::probeGpuTelemetry(float &tempC, float &powerW) {
    tempC = 0.0f;
    powerW = 0.0f;
#if defined(__linux__)
    if (!m_nvmlTried) {
        m_nvmlTried = true;
        m_nvmlLib = ::dlopen("libnvidia-ml.so.1", RTLD_LAZY | RTLD_LOCAL);
        if (m_nvmlLib) {
            using InitFn = int (*)();
            using GetHandleFn = int (*)(unsigned int, void **);
            auto initFn = reinterpret_cast<InitFn>(::dlsym(m_nvmlLib, "nvmlInit_v2"));
            auto handleFn = reinterpret_cast<GetHandleFn>(::dlsym(m_nvmlLib, "nvmlDeviceGetHandleByIndex_v2"));
            if (initFn && handleFn && initFn() == 0) {
                void *dev = nullptr;
                if (handleFn(0, &dev) == 0) {
                    m_nvmlDevice = dev;
                }
            }
        }
    }
    if (m_nvmlLib && m_nvmlDevice) {
        using TempFn = int (*)(void *, int, unsigned int *);
        using PowerFn = int (*)(void *, unsigned int *);
        auto tempFn = reinterpret_cast<TempFn>(::dlsym(m_nvmlLib, "nvmlDeviceGetTemperature"));
        auto powerFn = reinterpret_cast<PowerFn>(::dlsym(m_nvmlLib, "nvmlDeviceGetPowerUsage"));
        unsigned int t = 0, mw = 0;
        bool ok = false;
        if (tempFn && tempFn(m_nvmlDevice, 0, &t) == 0) {
            tempC = static_cast<float>(t);
            ok = true;
        }
        if (powerFn && powerFn(m_nvmlDevice, &mw) == 0) {
            powerW = static_cast<float>(mw) * 0.001f;
            ok = true;
        }
        if (ok) return true;
    }

    // Fallback: Linux DRM hwmon sysfs (AMD / Intel / Nouveau)
    QDir drmDir(QStringLiteral("/sys/class/drm"));
    const QStringList cards = drmDir.entryList({QStringLiteral("card[0-9]*")}, QDir::Dirs);
    for (const QString &card : cards) {
        if (card.contains(QLatin1Char('-'))) continue;
        QDir hwRoot(QStringLiteral("/sys/class/drm/%1/device/hwmon").arg(card));
        const QStringList hwmons = hwRoot.entryList({QStringLiteral("hwmon*")}, QDir::Dirs);
        for (const QString &hm : hwmons) {
            const QString base = hwRoot.filePath(hm);
            QFile tf(base + QStringLiteral("/temp1_input"));
            if (tf.open(QIODevice::ReadOnly)) {
                bool ok = false;
                const double milli = QString::fromLatin1(tf.readAll()).trimmed().toDouble(&ok);
                if (ok && milli > 0) tempC = static_cast<float>(milli / 1000.0);
            }
            for (const QString &pname : {QStringLiteral("/power1_average"), QStringLiteral("/power1_input")}) {
                QFile pf(base + pname);
                if (pf.open(QIODevice::ReadOnly)) {
                    bool ok = false;
                    const double micro = QString::fromLatin1(pf.readAll()).trimmed().toDouble(&ok);
                    if (ok && micro > 0) {
                        powerW = static_cast<float>(micro / 1e6);
                        break;
                    }
                }
            }
            if (tempC > 0.0f || powerW > 0.0f) return true;
        }
    }
#endif
    return false;
}

bool LiveTelemetryService::probeOnBattery() const {
#if defined(__linux__)
    QDir psDir(QStringLiteral("/sys/class/power_supply"));
    if (!psDir.exists()) return false;
    bool hasBattery = false;
    bool acOnline = false;
    for (const QString &name : psDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString p = psDir.filePath(name);
        QFile tf(p + QStringLiteral("/type"));
        if (!tf.open(QIODevice::ReadOnly)) continue;
        const QString type = QString::fromLatin1(tf.readAll()).trimmed();
        if (type == QStringLiteral("Mains")) {
            QFile of(p + QStringLiteral("/online"));
            if (of.open(QIODevice::ReadOnly) && QString::fromLatin1(of.readAll()).trimmed() == QStringLiteral("1")) {
                acOnline = true;
            }
        } else if (type == QStringLiteral("Battery")) {
            hasBattery = true;
            QFile sf(p + QStringLiteral("/status"));
            if (sf.open(QIODevice::ReadOnly) &&
                QString::fromLatin1(sf.readAll()).trimmed().compare(QStringLiteral("Discharging"), Qt::CaseInsensitive) == 0) {
                return true;
            }
        }
    }
    return hasBattery && !acOnline;
#else
    return false;
#endif
}

void LiveTelemetryService::pollHardwareAndEmit() {
    float temp = 0.0f, power = 0.0f;
    if (probeGpuTelemetry(temp, power)) {
        m_state.gpuTempC = temp;
        m_state.gpuPowerW = power;
    }
    m_onBattery = probeOnBattery();
    computeMeteorPeak();
    writeLiveStateJson();
    emit telemetryUpdated(m_state, m_onBattery);
}

void LiveTelemetryService::refreshWeatherIfDue() {
    if (m_offline || !m_weatherEnabled || m_weatherInFlight) return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (m_lastWeatherMs > 0 && (now - m_lastWeatherMs) < kWeatherTtlMs) return;

    if (std::abs(m_cfgLat) > 1e-4 || std::abs(m_cfgLon) > 1e-4) {
        fetchOpenMeteo(m_cfgLat, m_cfgLon);
    } else if ((std::abs(m_geoLat) > 1e-4 || std::abs(m_geoLon) > 1e-4) &&
               (now - m_lastGeoMs) < kGeoTtlMs) {
        fetchOpenMeteo(m_geoLat, m_geoLon);
    } else {
        fetchGeoThenWeather();
    }
}

void LiveTelemetryService::fetchGeoThenWeather() {
    m_weatherInFlight = true;
    QNetworkRequest req(QUrl(QStringLiteral("https://get.geojs.io/v1/ip/geo.json")));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(6000);
    QNetworkReply *reply = m_net.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            m_weatherInFlight = false;
            return;
        }
        const QJsonObject o = QJsonDocument::fromJson(reply->read(512 * 1024)).object();
        const double lat = o.value(QStringLiteral("latitude")).toString().toDouble();
        const double lon = o.value(QStringLiteral("longitude")).toString().toDouble();
        QString city = o.value(QStringLiteral("city")).toString().trimmed();
        const QString country = o.value(QStringLiteral("country")).toString().trimmed();
        if (!city.isEmpty() && !country.isEmpty()) city += QStringLiteral(", ") + country;
        else if (city.isEmpty()) city = country;
        if (std::abs(lat) > 1e-4 || std::abs(lon) > 1e-4) {
            m_geoLat = lat;
            m_geoLon = lon;
            m_geoCity = city;
            m_lastGeoMs = QDateTime::currentMSecsSinceEpoch();
            QSaveFile sf(m_cacheDir + QStringLiteral("/geo.json"));
            if (sf.open(QIODevice::WriteOnly)) {
                QJsonObject out{{QStringLiteral("lat"), lat}, {QStringLiteral("lon"), lon}, {QStringLiteral("city"), city}};
                sf.write(QJsonDocument(out).toJson(QJsonDocument::Compact));
                sf.commit();
            }
            emit locationResolved(lat, lon, city, false);
            fetchOpenMeteo(lat, lon);
        } else {
            m_weatherInFlight = false;
        }
    });
}

void LiveTelemetryService::fetchOpenMeteo(double lat, double lon) {
    m_weatherInFlight = true;
    const QString urlStr = QStringLiteral(
        "https://api.open-meteo.com/v1/forecast?latitude=%1&longitude=%2"
        "&current=temperature_2m,wind_speed_10m,precipitation,weather_code"
        "&temperature_unit=celsius&wind_speed_unit=kmh&precipitation_unit=mm")
        .arg(lat, 0, 'f', 4)
        .arg(lon, 0, 'f', 4);
    QNetworkRequest req{QUrl(urlStr)};
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(7000);
    QNetworkReply *reply = m_net.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        m_weatherInFlight = false;
        if (reply->error() != QNetworkReply::NoError) return;
        const QJsonObject cur = QJsonDocument::fromJson(reply->read(512 * 1024)).object()
                                    .value(QStringLiteral("current")).toObject();
        if (cur.isEmpty()) return;

        const int code = cur.value(QStringLiteral("weather_code")).toInt(0);
        m_state.weatherValid = true;
        m_state.weatherKind = wmoToWeatherKind(code);
        m_state.weatherTempC = static_cast<float>(cur.value(QStringLiteral("temperature_2m")).toDouble(20.0));
        m_state.weatherWindKmh = static_cast<float>(cur.value(QStringLiteral("wind_speed_10m")).toDouble(0.0));
        m_state.weatherPrecip = static_cast<float>(std::clamp(cur.value(QStringLiteral("precipitation")).toDouble(0.0) / 5.0, 0.0, 1.0));
        m_lastWeatherMs = QDateTime::currentMSecsSinceEpoch();

        const QString wkStr = (m_state.weatherKind == 2) ? QStringLiteral("rain")
                            : (m_state.weatherKind == 3 ? QStringLiteral("snow")
                            : (m_state.weatherKind == 1 ? QStringLiteral("cloudy") : QStringLiteral("clear")));
        QSaveFile sf(m_cacheDir + QStringLiteral("/weather.json"));
        if (sf.open(QIODevice::WriteOnly)) {
            QJsonObject cached{
                {QStringLiteral("weather_valid"), true},
                {QStringLiteral("weather_kind"), wkStr},
                {QStringLiteral("weather_temp_c"), m_state.weatherTempC},
                {QStringLiteral("weather_wind_kmh"), m_state.weatherWindKmh},
                {QStringLiteral("weather_precip"), m_state.weatherPrecip},
            };
            sf.write(QJsonDocument(cached).toJson(QJsonDocument::Compact));
            sf.commit();
        }
        writeLiveStateJson();
        emit telemetryUpdated(m_state, m_onBattery);
    });
}

void LiveTelemetryService::refreshCosmosIfDue() {
    if (m_offline || m_cosmosInFlight) return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (m_lastCosmosMs > 0 && (now - m_lastCosmosMs) < kCosmosTtlMs) return;
    fetchCosmos();
}

void LiveTelemetryService::fetchCosmos() {
    m_cosmosInFlight = true;
    m_lastCosmosMs = QDateTime::currentMSecsSinceEpoch();

    auto saveCosmosCache = [this]() {
        QSaveFile sf(m_cacheDir + QStringLiteral("/cosmos.json"));
        if (sf.open(QIODevice::WriteOnly)) {
            QJsonObject c{
                {QStringLiteral("kp_norm"), m_state.kpNorm},
                {QStringLiteral("solar_bz"), m_state.solarBz},
                {QStringLiteral("iss_prox"), m_state.issProx},
                {QStringLiteral("meteor_peak"), m_state.meteorPeak},
            };
            sf.write(QJsonDocument(c).toJson(QJsonDocument::Compact));
            sf.commit();
        }
        writeLiveStateJson();
        emit telemetryUpdated(m_state, m_onBattery);
    };

    // 1. NOAA Kp index
    QNetworkRequest kpReq(QUrl(QStringLiteral("https://services.swpc.noaa.gov/products/noaa-planetary-k-index.json")));
    kpReq.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    kpReq.setTransferTimeout(6000);
    QNetworkReply *kpRep = m_net.get(kpReq);
    connect(kpRep, &QNetworkReply::finished, this, [this, kpRep, saveCosmosCache]() {
        kpRep->deleteLater();
        m_cosmosInFlight = false;
        if (kpRep->error() != QNetworkReply::NoError) return;
        const QJsonArray arr = QJsonDocument::fromJson(kpRep->read(512 * 1024)).array();
        if (arr.size() >= 2) {
            const QJsonArray last = arr.last().toArray();
            if (last.size() >= 2) {
                bool ok = false;
                const double kp = last.at(1).toString().toDouble(&ok);
                if (ok) {
                    m_state.cosmosValid = true;
                    m_state.kpNorm = static_cast<float>(std::clamp(kp, 0.0, 9.0) / 9.0);
                    saveCosmosCache();
                }
            }
        }
    });

    // 2. NOAA Solar Wind Bz
    QNetworkRequest bzReq(QUrl(QStringLiteral("https://services.swpc.noaa.gov/products/solar-wind/mag-1-minute.json")));
    bzReq.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    bzReq.setTransferTimeout(6000);
    QNetworkReply *bzRep = m_net.get(bzReq);
    connect(bzRep, &QNetworkReply::finished, this, [this, bzRep, saveCosmosCache]() {
        bzRep->deleteLater();
        if (bzRep->error() != QNetworkReply::NoError) return;
        const QJsonArray arr = QJsonDocument::fromJson(bzRep->read(512 * 1024)).array();
        for (int i = arr.size() - 1; i >= 1; --i) {
            const QJsonArray row = arr.at(i).toArray();
            if (row.size() >= 4) {
                bool ok = false;
                const double bz = row.at(3).toString().toDouble(&ok);
                if (ok && std::isfinite(bz)) {
                    m_state.cosmosValid = true;
                    m_state.solarBz = static_cast<float>(std::clamp(bz / 15.0, -1.0, 1.0));
                    saveCosmosCache();
                    break;
                }
            }
        }
    });

    // 3. ISS proximity when coordinates are available
    const double lat = (std::abs(m_cfgLat) > 1e-4 || std::abs(m_cfgLon) > 1e-4) ? m_cfgLat : m_geoLat;
    const double lon = (std::abs(m_cfgLat) > 1e-4 || std::abs(m_cfgLon) > 1e-4) ? m_cfgLon : m_geoLon;
    if (std::abs(lat) > 1e-4 || std::abs(lon) > 1e-4) {
        QNetworkRequest issReq(QUrl(QStringLiteral("https://api.wheretheiss.at/v1/satellites/25544")));
        issReq.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        issReq.setTransferTimeout(6000);
        QNetworkReply *issRep = m_net.get(issReq);
        connect(issRep, &QNetworkReply::finished, this, [this, issRep, lat, lon, saveCosmosCache]() {
            issRep->deleteLater();
            if (issRep->error() != QNetworkReply::NoError) return;
            const QJsonObject o = QJsonDocument::fromJson(issRep->read(512 * 1024)).object();
            if (o.contains(QStringLiteral("latitude")) && o.contains(QStringLiteral("longitude"))) {
                const double km = haversineKm(lat, lon,
                                              o.value(QStringLiteral("latitude")).toDouble(),
                                              o.value(QStringLiteral("longitude")).toDouble());
                m_state.cosmosValid = true;
                m_state.issProx = static_cast<float>(std::clamp(1.0 - km / 2500.0, 0.0, 1.0));
                saveCosmosCache();
            }
        });
    }
}

void LiveTelemetryService::writeLiveStateJson() {
    const QString wkStr = (m_state.weatherKind == 2) ? QStringLiteral("rain")
                        : (m_state.weatherKind == 3 ? QStringLiteral("snow")
                        : (m_state.weatherKind == 1 ? QStringLiteral("clouds") : QStringLiteral("clear")));
    QJsonObject o{
        {QStringLiteral("weather_valid"), m_state.weatherValid},
        {QStringLiteral("weather_kind"), wkStr},
        {QStringLiteral("weather_temp_c"), m_state.weatherTempC},
        {QStringLiteral("weather_wind_kmh"), m_state.weatherWindKmh},
        {QStringLiteral("weather_precip"), m_state.weatherPrecip},
        {QStringLiteral("cosmos_valid"), m_state.cosmosValid},
        {QStringLiteral("kp_norm"), m_state.kpNorm},
        {QStringLiteral("solar_bz"), m_state.solarBz},
        {QStringLiteral("iss_prox"), m_state.issProx},
        {QStringLiteral("meteor_peak"), m_state.meteorPeak},
        {QStringLiteral("gpu_temp_c"), m_state.gpuTempC},
        {QStringLiteral("gpu_power_w"), m_state.gpuPowerW},
    };
    QSaveFile sf(m_cacheDir + QStringLiteral("/live_state.json"));
    if (sf.open(QIODevice::WriteOnly)) {
        sf.write(QJsonDocument(o).toJson(QJsonDocument::Compact));
        sf.commit();
    }
}
