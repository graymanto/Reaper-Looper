#pragma once

#include "ReaperFunctions.h"
#include "../core/engine/AudioStretcher.h"
#include <memory>
#include <vector>

namespace reaperlooper
{

/**
 * AudioStretcher backed by REAPER's own realtime time-stretch engine
 * (IReaperPitchShift - élastique etc., using the project's default
 * stretch mode), so audio clips follow the tempo without changing pitch.
 *
 * The stretcher is stateful and has latency, so:
 *  - each block's requested source position is compared with where the
 *    previous block left off; a jump (launch, seek, clip change) resets
 *    it and re-primes it at the new position;
 *  - priming pre-feeds the audio just *before* the start position (for a
 *    loop, its own tail - exactly what was heard before the wrap) and
 *    discards the output that covers it, so the first sample out is the
 *    start position, not latency-delayed. The latency is measured once,
 *    in prepare().
 *
 * Falls back to VarispeedStretcher when the sample's rate differs from
 * the output rate (the plugin resamples on load, so that only happens if
 * REAPER's rate changes mid-session).
 */
class ReaperStretcher final : public AudioStretcher
{
public:
    /** nullptr if REAPER's stretch API isn't available (not in REAPER, or an old version). */
    static std::unique_ptr<AudioStretcher> create (const ReaperFunctions& f);

    ~ReaperStretcher() override;

    void prepare (double outputSampleRate) override;
    void render (const AudioSample& sample, double sourceStartFrame, double sourceFramesPerOutputSample,
                 double loopLengthFrames, juce::AudioBuffer<float>& out, int outOffset, int numSamples) override;
    void stop() override { primed_ = false; }

private:
    explicit ReaperStretcher (IReaperPitchShift* ps);

    void configure (double tempo);
    void prime (const AudioSample& sample, double startFrame, double loopLengthFrames, double tempo);
    void feed (const AudioSample& sample, int frames, double loopLengthFrames);
    int pull (float* outL, float* outR, int frames, bool discard);

    IReaperPitchShift* ps_ { nullptr };
    VarispeedStretcher fallback_;
    std::vector<double> scratch_; // ReaSample is double (REASAMPLE_SIZE 8); checked in the .cpp

    double sampleRate_ { 44100.0 };
    int latencyFrames_ { 0 };   ///< Output frames of delay, measured at tempo 1.
    double tempo_ { 1.0 };
    bool primed_ { false };
    const AudioSample* lastSample_ { nullptr };
    double feedPos_ { 0.0 };    ///< Next source frame to feed in.
    double expectedPos_ { 0.0 };///< Source frame the next render() should ask for, if nothing jumped.
};

} // namespace reaperlooper
