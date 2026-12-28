#pragma once

#include <JuceHeader.h>
#include "core/model/AudioSample.h"
#include <optional>

namespace reaperlooper
{

/** Decodes audio files for audio clips (the core can't - it has no file-format support). Message thread. */
namespace AudioFileLoader
{
    struct Loaded
    {
        AudioSamplePtr sample;
        double durationSeconds { 0.0 };
        double metadataBpm { 0.0 }; ///< From an ACID chunk etc.; 0 if the file doesn't say.
    };

    /**
     * Reads the whole file (up to 10 minutes; at most 2 channels kept) and
     * resamples it to `targetSampleRate`, so playback never has to convert
     * rates. nullopt (with `error` filled) on failure.
     */
    std::optional<Loaded> load (const juce::File& file, double targetSampleRate, juce::String* error = nullptr);
}

} // namespace reaperlooper
