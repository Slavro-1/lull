#pragma once

#include <QList>
#include <QObject>
#include <QPointer>
#include <QQuickWindow>

#include <chrono>
#include <vector>

class SpringValue;

/* Window-wide, non-consuming pointer/key activity observer so any movement wakes the dock. */
class WindowActivityFilter : public QObject {
    Q_OBJECT
public:
    explicit WindowActivityFilter(QObject *parent = nullptr);
    void attachTo(QQuickWindow *window);

signals:
    void pointerActivity(qreal x, qreal y);
    void userActivity();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QPointF m_lastGlobalPos;
    bool m_hasPos = false;
};

/* Frame-driven 144 Hz analytical spring clock & real presentation cadence profiler.
   Bypasses Qt Quick's built-in 16 ms (~62 Hz) SpringAnimation step completely. */
class SpringClock : public QObject {
    Q_OBJECT
    Q_PROPERTY(double presentFps READ presentFps NOTIFY metricsChanged)
    Q_PROPERTY(double p50Ms READ p50Ms NOTIFY metricsChanged)
    Q_PROPERTY(double p95Ms READ p95Ms NOTIFY metricsChanged)
    Q_PROPERTY(double p99Ms READ p99Ms NOTIFY metricsChanged)
    Q_PROPERTY(double springStepsPerSec READ springStepsPerSec NOTIFY metricsChanged)
    Q_PROPERTY(int activeSprings READ activeSprings NOTIFY metricsChanged)
    Q_PROPERTY(bool paused READ paused NOTIFY pausedChanged)
    Q_PROPERTY(bool reducedMotion READ reducedMotion WRITE setReducedMotion NOTIFY reducedMotionChanged)

public:
    explicit SpringClock(QObject *parent = nullptr);
    static SpringClock *instance();

    void attachWindow(QQuickWindow *window);
    void registerSpring(SpringValue *spring);
    void unregisterSpring(SpringValue *spring);
    void requestFrame();

    double presentFps() const { return m_presentFps; }
    double p50Ms() const { return m_p50Ms; }
    double p95Ms() const { return m_p95Ms; }
    double p99Ms() const { return m_p99Ms; }
    double springStepsPerSec() const { return m_springStepsPerSec; }
    int activeSprings() const { return m_activeSprings; }
    bool paused() const { return m_paused; }
    QString pauseReason() const { return m_pauseReason; }
    void setExternalPaused(bool paused, const QString &reason = QString());
    bool reducedMotion() const { return m_reducedMotion; }
    void setReducedMotion(bool rm);

    Q_INVOKABLE void resetMetrics();

signals:
    void metricsChanged();
    void pausedChanged();
    void reducedMotionChanged();
    void frameTick(double dtSeconds, qint64 frameIndex);

private slots:
    void onAfterAnimating();
    void onFrameSwapped();
    void onWindowStateChanged();
    void onVisibleChanged(bool visible);

private:
    void updatePauseState();
    void publishMetrics(double nowSec);

    QPointer<QQuickWindow> m_window;
    QList<QPointer<SpringValue>> m_springs;
    std::chrono::steady_clock::time_point m_lastSync;
    std::chrono::steady_clock::time_point m_lastSwap;
    std::chrono::steady_clock::time_point m_lastMetricsPub;
    bool m_hasSync = false;
    bool m_hasSwap = false;
    bool m_paused = false;
    bool m_externalPaused = false;
    QString m_externalReason;
    QString m_pauseReason;
    bool m_reducedMotion = false;
    qint64 m_frameIndex = 0;

    std::vector<double> m_swapIntervalsMs;
    int m_springUniqueSteps = 0;
    double m_springActiveTimeSec = 0.0;
    double m_lastSpringActiveSec = 0.0;

    double m_presentFps = 0.0;
    double m_p50Ms = 0.0;
    double m_p95Ms = 0.0;
    double m_p99Ms = 0.0;
    double m_springStepsPerSec = 0.0;
    int m_activeSprings = 0;
};

/* Exact closed-form damped harmonic oscillator evaluated at true display dt (e.g. 6.94 ms @ 144 Hz).
   Preserves position and velocity seamlessly across mid-flight target changes. */
class SpringValue : public QObject {
    Q_OBJECT
    Q_PROPERTY(double target READ target WRITE setTarget NOTIFY targetChanged)
    Q_PROPERTY(double value READ value NOTIFY valueChanged)
    Q_PROPERTY(double velocity READ velocity NOTIFY valueChanged)
    Q_PROPERTY(double stiffness READ stiffness WRITE setStiffness NOTIFY configChanged)
    Q_PROPERTY(double dampingRatio READ dampingRatio WRITE setDampingRatio NOTIFY configChanged)
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)

public:
    explicit SpringValue(QObject *parent = nullptr);
    ~SpringValue() override;

    double target() const { return m_target; }
    void setTarget(double t);

    double value() const { return m_value; }
    double velocity() const { return m_velocity; }

    double stiffness() const { return m_stiffness; }
    void setStiffness(double k);

    double dampingRatio() const { return m_dampingRatio; }
    void setDampingRatio(double z);

    bool running() const { return m_running; }

    Q_INVOKABLE void snapTo(double v);

    /* Returns true if value changed by > epsilon this frame. */
    bool advance(double dt);

signals:
    void targetChanged();
    void valueChanged();
    void configChanged();
    void runningChanged();

private:
    double m_target = 0.0;
    double m_value = 0.0;
    double m_velocity = 0.0;
    double m_stiffness = 360.0;
    double m_dampingRatio = 0.87;
    bool m_running = false;
    bool m_initialized = false;
};
