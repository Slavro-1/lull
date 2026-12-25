#pragma once

#include "lull/types.hpp"

#include <memory>
#include <string>

namespace lull {

/*
 * Cross-platform procedural 20-preset soundscape synthesizer + dual-layer mixer +
 * 64-band log-spaced FFT spectrum analyzer built on miniaudio (PipeWire/Pulse/ALSA,
 * WASAPI, CoreAudio).
 */
class AudioEngine {
public:
    explicit AudioEngine(bool enablePlayback = true);
    ~AudioEngine();

    AudioEngine(const AudioEngine &) = delete;
    AudioEngine &operator=(const AudioEngine &) = delete;

    void configure(const AudioSettings &settings, const std::string &worldDefaultPreset);
    void setEnvironment(const AudioEnvState &env);
    void setExternalDuck(bool externalMediaPlaying);
    void triggerClick(float freqHz = 1100.0f);
    void triggerChime();
    void triggerTouchSound(float normX, float normY);

    AudioSnapshot snapshot() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace lull
