#pragma once

#include "../model/AudioSample.h"

namespace reaperlooper
{

/**
 * Renders an audio clip's sample at a given source position and speed.
 * One instance per Track (it may keep state between blocks - a real
 * time-stretcher does), used on the audio thread only.
 *
 * Every call says exactly where in the source this block should start
 * (derived from the clip's own beat position), so an implementation that
 * keeps internal state can detect a jump (launch, loop wrap, seek) and
 * re-sync, rather than drifting.
 */
class AudioStretcher
{
public:
    virtual ~AudioStretcher() = default;

    virtual void prepare (double outputSampleRate) { juce::ignoreUnused (outputSampleRate); }

    /**
     * ADDS `numSamples` frames into `out` (2 channels) starting at
     * `outOffset`. Source frame n of the output is at
     * sourceStartFrame + n * sourceFramesPerOutputSample, wrapped to
     * [0, loopLengthFrames). Positions beyond the sample's end are silent.
     */
    virtual void render (const AudioSample& sample, double sourceStartFrame, double sourceFramesPerOutputSample,
                         double loopLengthFrames, juce::AudioBuffer<float>& out, int outOffset, int numSamples) = 0;

    /** Playback stopped or switched clips: drop any buffered state. */
    virtual void stop() {}
};

/**
 * Tape-style playback: speed follows tempo, so pitch does too. Stateless
 * (each output frame is computed directly from the requested position),
 * so it never drifts. Used in tests, in the Standalone build, and as the
 * fallback when REAPER's stretcher isn't available.
 */
class VarispeedStretcher final : public AudioStretcher
{
public:
    void render (const AudioSample& sample, double sourceStartFrame, double sourceFramesPerOutputSample,
                 double loopLengthFrames, juce::AudioBuffer<float>& out, int outOffset, int numSamples) override;
};

} // namespace reaperlooper
