#include "MidiFileImport.h"
#include <cmath>

namespace reaperlooper::MidiFileImport
{

namespace
{
    constexpr double kMinNoteBeats = 1.0 / 64.0;
    constexpr double kUnterminatedNoteBeats = 0.25; // a note-on with no matching note-off
}

std::optional<Result> fromStream (juce::InputStream& in, double beatsPerBar)
{
    juce::MidiFile file;
    int fileType = 0;
    if (! file.readFrom (in, true, &fileType))
        return std::nullopt;

    const short timeFormat = file.getTimeFormat();
    if (timeFormat <= 0)
        return std::nullopt; // SMPTE frames, not ticks per quarter note

    const double ticksPerBeat = static_cast<double> (timeFormat);
    const double bar = beatsPerBar > 0.0 ? beatsPerBar : 4.0;

    Result result;
    double lastEnd = 0.0;

    for (int t = 0; t < file.getNumTracks(); ++t)
    {
        juce::MidiMessageSequence seq (*file.getTrack (t));
        seq.updateMatchedPairs();

        for (int i = 0; i < seq.getNumEvents(); ++i)
        {
            const auto* ev = seq.getEventPointer (i);
            if (! ev->message.isNoteOn())
                continue;

            MidiNote n;
            n.pitch = ev->message.getNoteNumber();
            n.velocity = juce::jlimit (1, 127, static_cast<int> (ev->message.getVelocity()));
            n.channel = ev->message.getChannel();
            n.startBeat = ev->message.getTimeStamp() / ticksPerBeat;

            const double endBeat = ev->noteOffObject != nullptr
                                     ? ev->noteOffObject->message.getTimeStamp() / ticksPerBeat
                                     : n.startBeat + kUnterminatedNoteBeats;
            n.lengthBeats = juce::jmax (kMinNoteBeats, endBeat - n.startBeat);

            lastEnd = juce::jmax (lastEnd, n.endBeat());
            result.notes.push_back (n);
        }
    }

    std::sort (result.notes.begin(), result.notes.end(),
               [] (const MidiNote& a, const MidiNote& b) { return a.startBeat < b.startBeat; });

    // A hair of tolerance so a note ending exactly on a barline doesn't add a bar.
    const double bars = std::ceil (lastEnd / bar - 1.0e-6);
    result.lengthBeats = juce::jmax (1.0, bars) * bar;
    return result;
}

std::optional<Result> fromFile (const juce::File& file, double beatsPerBar)
{
    juce::FileInputStream in (file);
    if (! in.openedOk())
        return std::nullopt;
    return fromStream (in, beatsPerBar);
}

bool isMidiFile (const juce::String& path)
{
    return path.endsWithIgnoreCase (".mid") || path.endsWithIgnoreCase (".midi");
}

} // namespace reaperlooper::MidiFileImport
