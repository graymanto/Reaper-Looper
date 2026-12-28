#include <catch2/catch_all.hpp>
#include "core/engine/MidiOutputMerger.h"

using namespace reaperlooper;

TEST_CASE ("channelForColumn maps columns onto 1-16, wrapping past 16", "[merger]")
{
    REQUIRE (MidiOutputMerger::channelForColumn (0) == 1);
    REQUIRE (MidiOutputMerger::channelForColumn (7) == 8);
    REQUIRE (MidiOutputMerger::channelForColumn (15) == 16);
    REQUIRE (MidiOutputMerger::channelForColumn (16) == 1);
}

TEST_CASE ("mergeAndClear re-channels each column onto its own channel", "[merger]")
{
    std::vector<juce::MidiBuffer> outs (3);
    outs[0].addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 10);
    outs[2].addEvent (juce::MidiMessage::noteOn (5, 64, (juce::uint8) 90), 20);
    outs[2].addEvent (juce::MidiMessage::noteOff (5, 64), 30);

    juce::MidiBuffer merged;
    MidiOutputMerger::mergeAndClear (outs, merged, 64);

    std::vector<std::pair<int, int>> seen; // (channel, sample)
    for (const auto m : merged)
        seen.emplace_back (m.getMessage().getChannel(), m.samplePosition);

    REQUIRE (seen == std::vector<std::pair<int, int>> { { 1, 10 }, { 3, 20 }, { 3, 30 } });

    for (const auto& b : outs)
        REQUIRE (b.isEmpty());
}

TEST_CASE ("mergeAndClear clamps out-of-block sample positions and leaves SysEx alone", "[merger]")
{
    std::vector<juce::MidiBuffer> outs (2);
    outs[1].addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 500);
    const juce::uint8 sysex[] = { 0x7E, 0x7F, 0x06, 0x01 };
    outs[1].addEvent (juce::MidiMessage::createSysExMessage (sysex, sizeof (sysex)), 0);

    juce::MidiBuffer merged;
    MidiOutputMerger::mergeAndClear (outs, merged, 128);

    int count = 0;
    for (const auto m : merged)
    {
        ++count;
        const auto msg = m.getMessage();
        if (msg.isNoteOn())
        {
            REQUIRE (msg.getChannel() == 2);
            REQUIRE (m.samplePosition == 127);
        }
        else
        {
            REQUIRE (msg.isSysEx());
        }
    }
    REQUIRE (count == 2);
}
