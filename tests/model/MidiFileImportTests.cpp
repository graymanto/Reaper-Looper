#include <catch2/catch_all.hpp>
#include "core/model/MidiFileImport.h"

using namespace reaperlooper;

namespace
{
    /** Writes a type-1 file at `tpq` ticks per quarter note; each note is (pitch, startBeat, lengthBeats). */
    juce::MemoryBlock makeFile (int tpq, std::vector<std::tuple<int, double, double>> notes, int channel = 1)
    {
        juce::MidiMessageSequence seq;
        for (auto [pitch, start, len] : notes)
        {
            seq.addEvent (juce::MidiMessage::noteOn (channel, pitch, (juce::uint8) 100), start * tpq);
            seq.addEvent (juce::MidiMessage::noteOff (channel, pitch), (start + len) * tpq);
        }
        seq.updateMatchedPairs();

        juce::MidiFile file;
        file.setTicksPerQuarterNote (tpq);
        file.addTrack (seq);

        juce::MemoryOutputStream out;
        file.writeTo (out);
        return out.getMemoryBlock();
    }

    std::optional<MidiFileImport::Result> import (const juce::MemoryBlock& data, double beatsPerBar = 4.0)
    {
        juce::MemoryInputStream in (data, false);
        return MidiFileImport::fromStream (in, beatsPerBar);
    }
}

TEST_CASE ("MIDI import converts ticks to beats independent of the file's resolution", "[midiimport]")
{
    for (int tpq : { 96, 480, 960 })
    {
        const auto r = import (makeFile (tpq, { { 60, 0.0, 1.0 }, { 64, 2.5, 0.5 } }));
        REQUIRE (r.has_value());
        REQUIRE (r->notes.size() == 2);
        REQUIRE (r->notes[0].pitch == 60);
        REQUIRE (r->notes[0].startBeat == Catch::Approx (0.0));
        REQUIRE (r->notes[0].lengthBeats == Catch::Approx (1.0));
        REQUIRE (r->notes[1].pitch == 64);
        REQUIRE (r->notes[1].startBeat == Catch::Approx (2.5));
        REQUIRE (r->notes[1].lengthBeats == Catch::Approx (0.5));
    }
}

TEST_CASE ("MIDI import rounds the loop length up to whole bars", "[midiimport]")
{
    REQUIRE (import (makeFile (480, { { 60, 0.0, 4.0 } }))->lengthBeats == Catch::Approx (4.0));  // ends on the barline
    REQUIRE (import (makeFile (480, { { 60, 4.0, 0.5 } }))->lengthBeats == Catch::Approx (8.0));  // spills into bar 2
    REQUIRE (import (makeFile (480, { { 60, 0.0, 1.0 } }), 3.0)->lengthBeats == Catch::Approx (3.0)); // 3/4 host
}

TEST_CASE ("MIDI import keeps leading silence and the source channel", "[midiimport]")
{
    const auto r = import (makeFile (480, { { 62, 1.5, 0.25 } }, 10));
    REQUIRE (r->notes[0].startBeat == Catch::Approx (1.5));
    REQUIRE (r->notes[0].channel == 10);
}

TEST_CASE ("MIDI import of a file with no notes gives an empty one-bar clip", "[midiimport]")
{
    const auto r = import (makeFile (480, {}));
    REQUIRE (r.has_value());
    REQUIRE (r->notes.empty());
    REQUIRE (r->lengthBeats == Catch::Approx (4.0));
}

TEST_CASE ("MIDI import rejects data that isn't a MIDI file", "[midiimport]")
{
    juce::MemoryBlock junk ("not a midi file", 15);
    REQUIRE_FALSE (import (junk).has_value());
}

TEST_CASE ("isMidiFile accepts .mid and .midi in any case", "[midiimport]")
{
    REQUIRE (MidiFileImport::isMidiFile ("/a/b/loop.mid"));
    REQUIRE (MidiFileImport::isMidiFile ("LOOP.MIDI"));
    REQUIRE_FALSE (MidiFileImport::isMidiFile ("loop.wav"));
}
