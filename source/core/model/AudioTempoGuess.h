#pragma once

#include <juce_core/juce_core.h>

namespace reaperlooper
{

/** Works out an audio loop's own tempo and length when it's imported. */
namespace AudioTempoGuess
{
    struct Result
    {
        double originalBpm { 120.0 };
        double lengthBeats { 4.0 };
        enum class Source { Metadata, FileName, Duration } source { Source::Duration };
    };

    /** "Drums_124bpm.wav", "loop 92 BPM", "bass-128-bpm" -> the tempo; 0 if none (or implausible). */
    double tempoFromFileName (const juce::String& fileName);

    /**
     * In priority order: a tempo from the file's metadata (e.g. an ACID
     * chunk; pass 0 if none), then one in the file name, then the
     * duration: assume the loop is a whole number of bars (a power of two
     * - 1, 2, 4, 8... - nearest to its length at the host tempo).
     * The length is the duration at that tempo, snapped to a whole beat
     * when it's within 2% of one (so tiny file-length padding doesn't make
     * the loop drift).
     */
    Result guess (double durationSeconds, double metadataBpm, const juce::String& fileName,
                  double hostBpm, double beatsPerBar);
}

} // namespace reaperlooper
