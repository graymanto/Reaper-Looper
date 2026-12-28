#include "AudioClip.h"
#include "../engine/AudioStretcher.h"

namespace reaperlooper
{

void AudioClip::renderAudio (AudioStretcher& stretcher, juce::AudioBuffer<float>& out, const ClipBlockContext& ctx) const
{
    const auto* s = sample_.get();
    if (s == nullptr || originalBpm_ <= 0.0 || ctx.numSamples <= 0)
        return;

    // Source frames per beat at the file's own tempo; everything below
    // follows from the clip's beat position, never from accumulated time.
    const double framesPerBeat = s->sampleRate * 60.0 / originalBpm_;
    stretcher.render (*s, ctx.localStartBeat * framesPerBeat, ctx.beatsPerSample * framesPerBeat,
                      lengthBeats_ * framesPerBeat, out, ctx.sampleOffset, ctx.numSamples);
}

juce::ValueTree AudioClip::toValueTree() const
{
    auto tree = Clip::toValueTree();
    tree.setProperty ("path", filePath_, nullptr);
    tree.setProperty ("originalBpm", originalBpm_, nullptr);
    tree.setProperty ("lengthBeats", lengthBeats_, nullptr);
    return tree;
}

void AudioClip::fromValueTree (const juce::ValueTree& tree)
{
    Clip::fromValueTree (tree);
    filePath_ = tree.getProperty ("path", juce::String()).toString();
    setOriginalBpm (static_cast<double> (tree.getProperty ("originalBpm", 120.0)));
    setLengthBeats (static_cast<double> (tree.getProperty ("lengthBeats", 4.0)));
}

} // namespace reaperlooper
