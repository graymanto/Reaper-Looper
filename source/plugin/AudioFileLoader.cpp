#include "AudioFileLoader.h"

namespace reaperlooper::AudioFileLoader
{

namespace
{
    constexpr double kMaxSeconds = 600.0;

    juce::AudioFormatManager& formats()
    {
        static juce::AudioFormatManager m;
        static const bool registered = (m.registerBasicFormats(), true);
        juce::ignoreUnused (registered);
        return m;
    }
}

std::optional<Loaded> load (const juce::File& file, double targetSampleRate, juce::String* error)
{
    auto fail = [error] (const juce::String& why) -> std::optional<Loaded>
    {
        if (error != nullptr)
            *error = why;
        return std::nullopt;
    };

    std::unique_ptr<juce::AudioFormatReader> reader (formats().createReaderFor (file));
    if (reader == nullptr)
        return fail ("not a readable audio file");
    if (reader->sampleRate <= 0.0 || reader->lengthInSamples <= 1)
        return fail ("the file is empty");
    if (reader->lengthInSamples / reader->sampleRate > kMaxSeconds)
        return fail ("longer than 10 minutes");

    const int channels = juce::jlimit (1, 2, static_cast<int> (reader->numChannels));
    const int srcFrames = static_cast<int> (reader->lengthInSamples);

    juce::AudioBuffer<float> src (channels, srcFrames);
    reader->read (&src, 0, srcFrames, 0, true, channels > 1);

    auto sample = std::make_shared<AudioSample>();
    const double target = targetSampleRate > 0.0 ? targetSampleRate : reader->sampleRate;
    sample->sampleRate = target;

    if (std::abs (reader->sampleRate - target) < 0.5)
    {
        sample->buffer = std::move (src);
    }
    else
    {
        const double ratio = reader->sampleRate / target; // input frames per output frame
        const int outFrames = static_cast<int> (std::floor (srcFrames / ratio));
        sample->buffer.setSize (channels, outFrames);
        for (int ch = 0; ch < channels; ++ch)
        {
            juce::LagrangeInterpolator interp;
            interp.process (ratio, src.getReadPointer (ch), sample->buffer.getWritePointer (ch), outFrames);
        }
    }

    Loaded result;
    result.durationSeconds = sample->getDurationSeconds();
    result.metadataBpm = reader->metadataValues.getValue (juce::WavAudioFormat::acidTempo, "0").getDoubleValue();
    result.sample = std::move (sample);
    return result;
}

} // namespace reaperlooper::AudioFileLoader
