#include "SpringSolver.h"

#include <QEvent>
#include <QHoverEvent>
#include <QMouseEvent>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

static SpringClock *g_clock = nullptr;

WindowActivityFilter::WindowActivityFilter(QObject *parent) : QObject(parent) {}

void WindowActivityFilter::attachTo(QQuickWindow *window) {
    if (window) window->installEventFilter(this);
}

bool WindowActivityFilter::eventFilter(QObject *watched, QEvent *event) {
    Q_UNUSED(watched);
    switch (event->type()) {
        case QEvent::MouseMove: {
            auto *me = static_cast<QMouseEvent *>(event);
            const QPointF p = me->position();
            if (!m_hasPos || (p - m_lastGlobalPos).manhattanLength() >= 1.5) {
                m_lastGlobalPos = p;
                m_hasPos = true;
                emit pointerActivity(p.x(), p.y());
                emit userActivity();
            }
            break;
        }
        case QEvent::HoverMove: {
            auto *he = static_cast<QHoverEvent *>(event);
            const QPointF p = he->position();
            if (!m_hasPos || (p - m_lastGlobalPos).manhattanLength() >= 1.5) {
                m_lastGlobalPos = p;
                m_hasPos = true;
                emit pointerActivity(p.x(), p.y());
                emit userActivity();
            }
            break;
        }
        case QEvent::Enter:
        case QEvent::HoverEnter:
        case QEvent::MouseButtonPress:
        case QEvent::Wheel:
        case QEvent::KeyPress:
        case QEvent::TouchBegin:
            emit userActivity();
            break;
        default:
            break;
    }
    return false;
}

SpringClock::SpringClock(QObject *parent) : QObject(parent) {
    g_clock = this;
    m_swapIntervalsMs.reserve(256);
    m_lastMetricsPub = std::chrono::steady_clock::now();
}

SpringClock *SpringClock::instance() {
    return g_clock;
}

void SpringClock::attachWindow(QQuickWindow *window) {
    m_window = window;
    if (!m_window) return;
    connect(m_window, &QQuickWindow::afterAnimating,
            this, &SpringClock::onAfterAnimating, Qt::DirectConnection);
    connect(m_window, &QQuickWindow::frameSwapped,
            this, &SpringClock::onFrameSwapped, Qt::DirectConnection);
    connect(m_window, &QWindow::windowStateChanged,
            this, &SpringClock::onWindowStateChanged);
    connect(m_window, &QWindow::visibleChanged,
            this, &SpringClock::onVisibleChanged);
    updatePauseState();
}

void SpringClock::registerSpring(SpringValue *spring) {
    if (spring) m_springs.append(spring);
}

void SpringClock::unregisterSpring(SpringValue *spring) {
    m_springs.removeAll(spring);
}

void SpringClock::requestFrame() {
    if (m_window && !m_paused) {
        m_window->update();
    }
}

void SpringClock::setReducedMotion(bool rm) {
    if (rm == m_reducedMotion) return;
    m_reducedMotion = rm;
    emit reducedMotionChanged();
}

void SpringClock::resetMetrics() {
    m_swapIntervalsMs.clear();
    m_springUniqueSteps = 0;
    m_springActiveTimeSec = 0.0;
    m_hasSwap = false;
}

void SpringClock::onWindowStateChanged() {
    updatePauseState();
}

void SpringClock::onVisibleChanged(bool) {
    updatePauseState();
}

void SpringClock::setExternalPaused(bool paused, const QString &reason) {
    if (m_externalPaused == paused && m_externalReason == reason) return;
    m_externalPaused = paused;
    m_externalReason = paused ? reason : QString();
    updatePauseState();
}

void SpringClock::updatePauseState() {
    const bool winHidden = !m_window || !m_window->isVisible() ||
                           (m_window->windowStates() & Qt::WindowMinimized);
    const bool nextPaused = winHidden || m_externalPaused;
    const QString nextReason = winHidden ? QStringLiteral("minimized")
                                         : (m_externalPaused ? m_externalReason : QString());
    m_pauseReason = nextReason;
    if (nextPaused != m_paused) {
        m_paused = nextPaused;
        if (std::getenv("LULL_STUDIO_LOG_LIFECYCLE")) {
            std::fprintf(stderr, "[LIFECYCLE] paused=%d reason=%s\n",
                         m_paused ? 1 : 0, m_pauseReason.toUtf8().constData());
            std::fflush(stderr);
        }
        if (!m_paused) {
            m_hasSync = false;
            m_hasSwap = false;
            if (m_window) m_window->update();
        }
        emit pausedChanged();
    }
}

void SpringClock::onAfterAnimating() {
    if (m_paused) return;
    const auto now = std::chrono::steady_clock::now();
    double dt = 1.0 / 144.0;
    if (m_hasSync) {
        dt = std::chrono::duration<double>(now - m_lastSync).count();
        dt = std::clamp(dt, 0.0005, 0.05);
    }
    m_lastSync = now;
    m_hasSync = true;
    m_frameIndex++;

    int active = 0;
    bool anyAdvanced = false;
    for (int i = m_springs.size() - 1; i >= 0; --i) {
        SpringValue *sp = m_springs[i].data();
        if (!sp) {
            m_springs.removeAt(i);
            continue;
        }
        if (sp->running()) {
            active++;
            if (m_reducedMotion) {
                sp->snapTo(sp->target());
                anyAdvanced = true;
            } else if (sp->advance(dt)) {
                anyAdvanced = true;
            }
        }
    }
    m_activeSprings = active;
    if (anyAdvanced) {
        m_springUniqueSteps++;
        m_springActiveTimeSec += dt;
        m_lastSpringActiveSec = std::chrono::duration<double>(now.time_since_epoch()).count();
    }

    emit frameTick(dt, m_frameIndex);

    if (active > 0 && m_window) {
        m_window->update();
    }
}

void SpringClock::onFrameSwapped() {
    if (m_paused) return;
    const auto now = std::chrono::steady_clock::now();
    if (m_hasSwap) {
        const double ms = std::chrono::duration<double, std::milli>(now - m_lastSwap).count();
        if (ms > 0.2 && ms < 250.0) {
            m_swapIntervalsMs.push_back(ms);
            if (m_swapIntervalsMs.size() > 180) {
                m_swapIntervalsMs.erase(m_swapIntervalsMs.begin());
            }
        }
    }
    m_lastSwap = now;
    m_hasSwap = true;

    const double sincePub = std::chrono::duration<double>(now - m_lastMetricsPub).count();
    if (sincePub >= 0.35) {
        const double nowSec = std::chrono::duration<double>(now.time_since_epoch()).count();
        publishMetrics(nowSec);
        m_lastMetricsPub = now;
    }
}

void SpringClock::publishMetrics(double nowSec) {
    if (m_springUniqueSteps >= 2 && m_springActiveTimeSec > 0.005) {
        m_springStepsPerSec = static_cast<double>(m_springUniqueSteps) / m_springActiveTimeSec;
        m_springUniqueSteps = 0;
        m_springActiveTimeSec = 0.0;
    } else if (m_activeSprings == 0 && (nowSec - m_lastSpringActiveSec) > 2.5) {
        m_springStepsPerSec = 0.0;
        m_springUniqueSteps = 0;
        m_springActiveTimeSec = 0.0;
    }

    if (!m_swapIntervalsMs.empty()) {
        std::vector<double> sorted = m_swapIntervalsMs;
        std::sort(sorted.begin(), sorted.end());
        double sum = 0.0;
        for (double v : sorted) sum += v;
        const double mean = sum / static_cast<double>(sorted.size());
        m_presentFps = (mean > 0.01) ? (1000.0 / mean) : 0.0;
        const auto pct = [&](double p) -> double {
            const size_t idx = std::min(sorted.size() - 1,
                                        static_cast<size_t>(std::floor(p * static_cast<double>(sorted.size() - 1))));
            return sorted[idx];
        };
        m_p50Ms = pct(0.50);
        m_p95Ms = pct(0.95);
        m_p99Ms = pct(0.99);
    }
    QMetaObject::invokeMethod(this, [this]() { emit metricsChanged(); }, Qt::QueuedConnection);
}

SpringValue::SpringValue(QObject *parent) : QObject(parent) {
    if (SpringClock *clk = SpringClock::instance()) {
        clk->registerSpring(this);
    }
}

SpringValue::~SpringValue() {
    if (SpringClock *clk = SpringClock::instance()) {
        clk->unregisterSpring(this);
    }
}

void SpringValue::setTarget(double t) {
    if (!m_initialized) {
        m_initialized = true;
        m_target = t;
        m_value = t;
        m_velocity = 0.0;
        emit targetChanged();
        emit valueChanged();
        return;
    }
    if (std::abs(t - m_target) < 1e-7) return;
    m_target = t;
    emit targetChanged();
    if (SpringClock *clk = SpringClock::instance(); clk && clk->reducedMotion()) {
        snapTo(t);
        return;
    }
    if (!m_running) {
        m_running = true;
        emit runningChanged();
    }
    if (SpringClock *clk = SpringClock::instance()) {
        clk->requestFrame();
    }
}

void SpringValue::setStiffness(double k) {
    k = std::clamp(k, 10.0, 4000.0);
    if (std::abs(k - m_stiffness) < 1e-6) return;
    m_stiffness = k;
    emit configChanged();
}

void SpringValue::setDampingRatio(double z) {
    z = std::clamp(z, 0.15, 2.0);
    if (std::abs(z - m_dampingRatio) < 1e-6) return;
    m_dampingRatio = z;
    emit configChanged();
}

void SpringValue::snapTo(double v) {
    m_initialized = true;
    m_target = v;
    m_value = v;
    m_velocity = 0.0;
    if (m_running) {
        m_running = false;
        emit runningChanged();
    }
    emit targetChanged();
    emit valueChanged();
}

bool SpringValue::advance(double dt) {
    if (!m_running) return false;
    const double prev = m_value;
    const double x0 = m_value - m_target;
    const double v0 = m_velocity;
    const double omega0 = std::sqrt(m_stiffness);
    const double zeta = m_dampingRatio;

    double x1 = 0.0;
    double v1 = 0.0;

    if (zeta < 1.0 - 1e-4) {
        const double omegaD = omega0 * std::sqrt(1.0 - zeta * zeta);
        const double decay = std::exp(-zeta * omega0 * dt);
        const double c = std::cos(omegaD * dt);
        const double s = std::sin(omegaD * dt);
        const double A = x0;
        const double B = (v0 + zeta * omega0 * x0) / omegaD;
        x1 = decay * (A * c + B * s);
        v1 = decay * ((-zeta * omega0 * A + omegaD * B) * c +
                      (-zeta * omega0 * B - omegaD * A) * s);
    } else if (zeta > 1.0 + 1e-4) {
        const double root = std::sqrt(zeta * zeta - 1.0);
        const double r1 = -omega0 * (zeta - root);
        const double r2 = -omega0 * (zeta + root);
        const double c2 = (v0 - r1 * x0) / (r2 - r1);
        const double c1 = x0 - c2;
        const double e1 = std::exp(r1 * dt);
        const double e2 = std::exp(r2 * dt);
        x1 = c1 * e1 + c2 * e2;
        v1 = c1 * r1 * e1 + c2 * r2 * e2;
    } else {
        const double decay = std::exp(-omega0 * dt);
        const double A = x0;
        const double B = v0 + omega0 * x0;
        x1 = (A + B * dt) * decay;
        v1 = (B - omega0 * (A + B * dt)) * decay;
    }

    if (std::abs(x1) < 1e-4 && std::abs(v1) < 1e-3) {
        m_value = m_target;
        m_velocity = 0.0;
        m_running = false;
        emit valueChanged();
        emit runningChanged();
        return std::abs(m_value - prev) > 1e-7;
    }

    m_value = m_target + x1;
    m_velocity = v1;
    emit valueChanged();
    return std::abs(m_value - prev) > 1e-7;
}
