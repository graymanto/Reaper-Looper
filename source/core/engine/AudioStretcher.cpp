#include "AudioStretcher.h"
#include <cmath>

namespace reaperlooper
{

void VarispeedStretcher::render (const AudioSample& sample, double sourceStartFrame, double sourceFramesPerOutputSample,
                                 double loopLengthFrames, juce::AudioBuffer<float>& out, int outOffset, int numSamples)
{
    const int numFrames = sample.getNumFrames();
    const int srcChannels = sample.buffer.getNumChannels();
    if (numFrames <= 1 || srcChannels <= 0 || loopLengthFrames <= 0.0 || out.getNumChannels() < 2)
        return;

    const float* srcL = sample.buffer.getReadPointer (0);
    const float* srcR = sample.buffer.getReadPointer (srcChannels > 1 ? 1 : 0);
    float* outL = out.getWritePointer (0, outOffset);
    float* outR = out.getWritePointer (1, outOffset);

    for (int i = 0; i < numSamples; ++i)
    {
        double pos = std::fmod (sourceStartFrame + i * sourceFramesPerOutputSample, loopLengthFrames);
        if (pos < 0.0)
            pos += loopLengthFrames;

        const int i0 = static_cast<int> (pos);
        if (i0 >= numFrames - 1)
            continue; // past the end of the audio (loop longer than the file): silence

        const float frac = static_cast<float> (pos - i0);
        outL[i] += srcL[i0] + frac * (srcL[i0 + 1] - srcL[i0]);
        outR[i] += srcR[i0] + frac * (srcR[i0 + 1] - srcR[i0]);
    }
}

} // namespace reaperlooper
