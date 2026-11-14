#include "ReaperCellSync.h"
#include "TrackRegistry.h"
#include <juce_core/juce_core.h>

namespace reaperlooper
{

namespace
{
    constexpr const char* kShadowTrackName = "ReaperLooper Cells (hidden - do not edit)";

    // Far outside any realistic project length, so shadow items never
    // appear in the arrangement a user is actually scrolled to.
    constexpr double kShadowAreaStartBeats = 1.0e6;
    constexpr double kSlotWidthBeats = 256.0; // 64 bars at 4/4 - generous headroom for a long clip.
    constexpr int kRowStride = 1024;          // ceiling on rows per track before slots could collide.

    /** Project quarter-note position -> take-relative MIDI ticks. See the header's unit note. */
    double projQnToTakePpq (const ReaperFunctions& f, MediaItem_Take* take, double projQn)
    {
        const double timeSec = f.timeMap_QNToTime (projQn);
        return f.midi_getPPQPosFromProjTime (take, timeSec);
    }

    /** Take-relative MIDI ticks -> project quarter-note position. See the header's unit note. */
    double takePpqToProjQn (const ReaperFunctions& f, MediaItem_Take* take, double ppq)
    {
        const double timeSec = f.midi_getProjTimeFromPPQPos (take, ppq);
        int measure = 0, cml = 0, cdenom = 0;
        double fullbeats = 0.0;
        f.timeMap2_timeToBeats (nullptr, timeSec, &measure, &cml, &fullbeats, &cdenom);
        return fullbeats;
    }
}

double ReaperCellSync::slotStartBeats (int track, int row) noexcept
{
    return kShadowAreaStartBeats + (static_cast<double> (track) * kRowStride + static_cast<double> (row)) * kSlotWidthBeats;
}

MediaTrack* ReaperCellSync::ensureShadowTrack (const ReaperFunctions& f, ReaProject* proj)
{
    if (shadowTrack_ != nullptr)
        return shadowTrack_;

    for (const auto& t : TrackRegistry::listTracks (f, proj))
    {
        if (t.name == kShadowTrackName)
        {
            shadowTrack_ = t.track;
            return shadowTrack_;
        }
    }

    shadowTrack_ = TrackRegistry::createTrack (f, proj, kShadowTrackName);
    if (shadowTrack_ != nullptr && f.getSetMediaTrackInfo != nullptr)
    {
        bool muteOn = true;
        f.getSetMediaTrackInfo (shadowTrack_, "B_MUTE", &muteOn);
    }

    return shadowTrack_;
}

MediaItem_Take* ReaperCellSync::syncNotesToItem (const ReaperFunctions& f, ReaProject* proj, int track, int row,
                                                  const std::vector<MidiNote>& notes, double lengthBeats)
{
    if (f.createNewMIDIItemInProj == nullptr || f.getActiveTake == nullptr || f.midi_insertNote == nullptr
        || f.timeMap_QNToTime == nullptr || f.midi_getPPQPosFromProjTime == nullptr)
        return nullptr;

    auto* shadow = ensureShadowTrack (f, proj);
    if (shadow == nullptr)
        return nullptr;

    const auto key = std::make_pair (track, row);
    if (auto it = shadowItems_.find (key); it != shadowItems_.end())
    {
        if (f.deleteTrackMediaItem != nullptr)
            f.deleteTrackMediaItem (shadow, it->second);
        shadowItems_.erase (it);
    }

    const double startQn = slotStartBeats (track, row);
    const double endQn = startQn + juce::jmax (0.25, lengthBeats);
    const bool qnMode = true;
    auto* item = f.createNewMIDIItemInProj (shadow, startQn, endQn, &qnMode);
    if (item == nullptr)
        return nullptr;

    shadowItems_[key] = item;

    auto* take = f.getActiveTake (item);
    if (take == nullptr)
        return nullptr;

    for (const auto& n : notes)
    {
        const double startPpq = projQnToTakePpq (f, take, startQn + n.startBeat);
        const double endPpq = projQnToTakePpq (f, take, startQn + n.endBeat());
        f.midi_insertNote (take, false, false, startPpq, endPpq, n.channel, n.pitch, n.velocity, nullptr);
    }

    return take;
}

std::vector<MidiNote> ReaperCellSync::readNotesFromItem (const ReaperFunctions& f, int track, int row) const
{
    std::vector<MidiNote> result;

    const auto it = shadowItems_.find (std::make_pair (track, row));
    if (it == shadowItems_.end() || f.getActiveTake == nullptr || f.midi_countEvts == nullptr || f.midi_getNote == nullptr)
        return result;

    auto* take = f.getActiveTake (it->second);
    if (take == nullptr)
        return result;

    const double startQn = slotStartBeats (track, row);

    int numNotes = 0, numCcs = 0, numText = 0;
    f.midi_countEvts (take, &numNotes, &numCcs, &numText);

    result.reserve (static_cast<size_t> (juce::jmax (0, numNotes)));
    for (int i = 0; i < numNotes; ++i)
    {
        bool selected = false, muted = false;
        double startPpq = 0.0, endPpq = 0.0;
        int chan = 0, pitch = 0, vel = 0;

        if (! f.midi_getNote (take, i, &selected, &muted, &startPpq, &endPpq, &chan, &pitch, &vel))
            continue;

        MidiNote n;
        n.channel = chan;
        n.pitch = pitch;
        n.velocity = vel;
        n.startBeat = juce::jmax (0.0, takePpqToProjQn (f, take, startPpq) - startQn);
        n.lengthBeats = juce::jmax (1.0e-6, takePpqToProjQn (f, take, endPpq) - startQn - n.startBeat);
        result.push_back (n);
    }

    return result;
}

void ReaperCellSync::openNativeEditor (const ReaperFunctions& f, ReaProject* proj, int track, int row) const
{
    const auto it = shadowItems_.find (std::make_pair (track, row));
    if (it == shadowItems_.end()
        || f.selectAllMediaItems == nullptr || f.setMediaItemSelected == nullptr || f.main_OnCommand == nullptr)
        return;

    f.selectAllMediaItems (proj, false);
    f.setMediaItemSelected (it->second, true);
    f.main_OnCommand (40153, 0); // "Item properties: Open in built-in MIDI editor"
}

bool ReaperCellSync::hasItem (int track, int row) const noexcept
{
    return shadowItems_.find (std::make_pair (track, row)) != shadowItems_.end();
}

} // namespace reaperlooper
