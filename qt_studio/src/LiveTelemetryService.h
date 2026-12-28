#pragma once

#include "lull/types.hpp"

#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QTimer>

/* Native C++20/Qt6 telemetry service replacing Python live_bridge_loop:
   - Async Weather (GeoJS + Open-Meteo geocoding & forecast, 60-min cache)
   - Async Cosmos (NOAA Kp + Solar Wind Bz + ISS proximity + Gaussian meteor showers, 5-min cache)
   - Direct Linux GPU telemetry (dlopen libnvidia-ml.so.1 -> DRM hwmon fallback; zero subprocesses)
   - Battery/AC detection for battery_auto_eco
   - Feeds LiveExternalState + resolved location directly into LullCanvasItem and mirrors cache/live_state.json */
class LiveTelemetryService : public QObject {
    Q_OBJECT
public:
    explicit LiveTelemetryService(const QString &cacheDir, QObject *parent = nullptr);
    ~LiveTelemetryService() override;

    void start();
    void setPaused(bool paused);
    void configure(bool weatherEnabled, double lat, double lon, const QString &city = QString());
    void searchCity(const QString &cityName);
    void clearManualLocation();

    lull::LiveExternalState state() const { return m_state; }
    bool onBattery() const { return m_onBattery; }
    double effectiveLat() const;
    double effectiveLon() const;
    QString effectiveCity() const;
    QString weatherSummary() const;

signals:
    void telemetryUpdated(const lull::LiveExternalState &state, bool onBattery);
    void locationResolved(double lat, double lon, const QString &city, bool fromCitySearch);
    void citySearchFailed(const QString &message);

private:
    void pollHardwareAndEmit();
    void refreshWeatherIfDue();
    void refreshCosmosIfDue();
    void fetchGeoThenWeather();
    void fetchOpenMeteo(double lat, double lon);
    void fetchCosmos();
    void computeMeteorPeak();
    void loadCachedFiles();
    void writeLiveStateJson();
    bool probeGpuTelemetry(float &tempC, float &powerW);
    bool probeOnBattery() const;

    QString m_cacheDir;
    QNetworkAccessManager m_net;
    QTimer m_hwTimer;
    QTimer m_netTimer;

    bool m_weatherEnabled = false;
    bool m_offline = false;
    double m_cfgLat = 0.0;
    double m_cfgLon = 0.0;
    QString m_cfgCity;
    double m_geoLat = 0.0;
    double m_geoLon = 0.0;
    QString m_geoCity;
    qint64 m_lastGeoMs = 0;
    qint64 m_lastWeatherMs = 0;
    qint64 m_lastCosmosMs = 0;
    bool m_weatherInFlight = false;
    bool m_cosmosInFlight = false;

    lull::LiveExternalState m_state;
    bool m_onBattery = false;

    // Optional runtime-loaded NVML handle (Linux NVIDIA GPUs, zero subprocess forks)
    void *m_nvmlLib = nullptr;
    void *m_nvmlDevice = nullptr;
    bool m_nvmlTried = false;
};
