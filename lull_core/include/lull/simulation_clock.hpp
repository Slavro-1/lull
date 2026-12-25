#pragma once

#include "lull/types.hpp"

namespace lull {

class SimulationClock {
public:
    void setLocation(double latDeg, double lonDeg);
    void setPointer(float u, float v);
    void triggerTouch(float u, float v, float strength, bool down);
    void resetElapsed();

    void step(double dtSec,
              const WorldManifest &world,
              const LookSettings &look,
              const SceneTuning &tuning,
              const AudioSnapshot &audio,
              const LiveExternalState &live,
              bool hasAlbumArt);

    const GlobalsUniform &globals() const { return m_globals; }
    float amberAmount() const { return m_amberSmooth; }
    float roomLightAmount() const { return m_roomLightSmooth; }
    float vinylMoodStrength() const { return m_vinylMoodSmooth; }
    float elapsedSeconds() const { return static_cast<float>(m_elapsed); }
    uint64_t frameIndex() const { return m_frameIndex; }

    void setPassResolutionAndIndex(float w, float h, int passIndex);

private:
    bool m_hasCustomLocation = false;
    double m_latDeg = 32.0;
    double m_lonDeg = 0.0;
    double m_elapsed = 0.0;
    uint64_t m_frameIndex = 0;

    float m_pointerU = 0.5f;
    float m_pointerV = 0.5f;
    float m_parallaxX = 0.0f;
    float m_parallaxY = 0.0f;

    float m_touchU = 0.5f;
    float m_touchV = 0.5f;
    float m_touchRadius = 0.0f;
    float m_touchEnergy = 0.0f;
    bool m_touchDown = false;

    float m_stillness = 0.0f;
    float m_amberSmooth = 0.0f;
    float m_roomLightSmooth = 0.0f;
    float m_vinylMoodSmooth = 0.0f;

    GlobalsUniform m_globals;
};

} // namespace lull
