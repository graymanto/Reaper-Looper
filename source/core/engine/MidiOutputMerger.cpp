#include "MidiOutputMerger.h"

namespace reaperlooper::MidiOutputMerger
{

void mergeAndClear (std::vector<juce::MidiBuffer>& trackOutputs, juce::MidiBuffer& output, int numSamples)
{
    const int lastSample = juce::jmax (0, numSamples - 1);

    for (size_t i = 0; i < trackOutputs.size(); ++i)
    {
        const int channel = channelForColumn (static_cast<int> (i));

        for (const auto metadata : trackOutputs[i])
        {
            auto msg = metadata.getMessage();
            if (msg.getChannel() > 0) // 0 = not a channel message (SysEx, meta)
                msg.setChannel (channel);

            output.addEvent (msg, juce::jlimit (0, lastSample, metadata.samplePosition));
        }

        trackOutputs[i].clear();
    }
}

} // namespace reaperlooper::MidiOutputMerger
