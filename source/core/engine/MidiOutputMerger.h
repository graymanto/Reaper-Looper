#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>

namespace reaperlooper
{

/**
 * Turns Session's per-column MIDI (one buffer per grid track) into the
 * plugin's single MIDI output stream.
 *
 * Each column's channel messages are rewritten onto that column's
 * dedicated MIDI channel (channelForColumn) - the same channel TrackRouter
 * filters that column's REAPER send to, which is what makes "route column N
 * onto track X" deliver exactly column N's notes to X. Clips' own note
 * channels are therefore ignored on output, by design.
 *
 * Known limitation: only 16 channels exist, so columns 17+ wrap around and
 * share a channel with column (N - 16). Lifting that needs REAPER's MIDI
 * bus bits in I_MIDIFLAGS (see the plan), not done yet.
 */
namespace MidiOutputMerger
{
    /** 0-based grid column -> 1-16. */
    inline int channelForColumn (int column) noexcept
    {
        return ((column < 0 ? 0 : column) % 16) + 1;
    }

    /**
     * Appends every event from trackOutputs[i] into `output` (channel
     * messages re-channelled to channelForColumn(i); sample positions
     * clamped to [0, numSamples - 1]) and then clears each trackOutputs
     * buffer, ready for the next block.
     */
    void mergeAndClear (std::vector<juce::MidiBuffer>& trackOutputs, juce::MidiBuffer& output, int numSamples);
}

} // namespace reaperlooper
