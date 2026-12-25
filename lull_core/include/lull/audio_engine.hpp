#pragma once

#include "lull/types.hpp"

#include <memory>
#include <string>
#include <vector>

namespace lull {

/*
 * Cross-platform musical ambient engine built on TinySoundFont (real studio-recorded
 * acoustic instruments) + generative MusicComposer + Dattorro concert-hall reverb +
 * soft nature texture beds + 64-band FFT spectrum analyzer on miniaudio.
 */
class AudioEngine {
public:
    explicit AudioEngine(bool enablePlayback = true);
    ~AudioEngine();

    AudioEngine(const AudioEngine &) = delete;
    AudioEngine &operator=(const AudioEngine &) = delete;

    void setSoundFontPath(const std::string &sf2Path);
    bool hasSoundFont() const;

    void configure(const AudioSettings &settings, const std::string &worldDefaultPreset);
    void setEnvironment(const AudioEnvState &env);
    void setExternalDuck(bool externalMediaPlaying);
    void setMasterFade(float fade01);
    void triggerClick(float freqHz = 1100.0f);
    void triggerChime();
    void triggerTouchSound(float normX, float normY);

    /* Deterministic offline stereo float render (48kHz interleaved L/R) for quality testing & export. */
    bool renderOfflineSamples(const std::string &presetId,
                              float durationSec,
                              std::vector<float> &outStereoInterleaved) const;

    AudioSnapshot snapshot() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace lull
