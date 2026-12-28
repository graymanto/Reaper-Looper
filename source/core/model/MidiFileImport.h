#pragma once

#include "MidiNote.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <optional>
#include <vector>

namespace reaperlooper
{

/** Turns a Standard MIDI File into clip content: notes in clip-local quarter notes, plus a loop length. */
namespace MidiFileImport
{
    struct Result
    {
        std::vector<MidiNote> notes;
        double lengthBeats { 4.0 };
    };

    /**
     * Reads every track of the file, merged. Timing is the file's own
     * ticks-per-quarter-note (its tempo map is ignored - a clip plays in
     * the host's tempo, like Ableton/Logic imports). Leading silence is
     * kept. The loop length is the last note's end rounded up to whole
     * bars of `beatsPerBar` (at least one bar).
     *
     * nullopt for an unreadable file or an SMPTE-timed one (no musical
     * beat grid to map onto). A readable file with no notes gives an
     * empty, one-bar result.
     */
    std::optional<Result> fromStream (juce::InputStream& in, double beatsPerBar);
    std::optional<Result> fromFile (const juce::File& file, double beatsPerBar);

    /** True for the extensions we accept (.mid, .midi), case-insensitive. */
    bool isMidiFile (const juce::String& path);
}

} // namespace reaperlooper
