#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <memory>

namespace reaperlooper
{

/**
 * Decoded audio for an audio clip, shared (immutably) between the clip
 * and anything else holding it. Decoding happens outside the core (the
 * plugin layer owns file formats); the core only plays it.
 */
struct AudioSample
{
    juce::AudioBuffer<float> buffer; ///< 1 or 2 channels.
    double sampleRate { 44100.0 };

    int getNumFrames() const noexcept { return buffer.getNumSamples(); }
    double getDurationSeconds() const noexcept { return sampleRate > 0.0 ? getNumFrames() / sampleRate : 0.0; }
};

using AudioSamplePtr = std::shared_ptr<const AudioSample>;

} // namespace reaperlooper
