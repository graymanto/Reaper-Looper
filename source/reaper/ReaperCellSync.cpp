#include "ReaperCellSync.h"
#include "TrackRegistry.h"
#include "MidiItemUnits.h"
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
    constexpr const char* kCellTagKey = "P_EXT:ReaperLooperCell";

    void tagItem (const ReaperFunctions& f, MediaItem* item, int track, int row)
    {
        if (f.getSetMediaItemInfo_String == nullptr)
            return;
        auto tag = juce::String (track) + ":" + juce::String (row);
        char buf[64] {};
        tag.copyToUTF8 (buf, sizeof (buf));
        f.getSetMediaItemInfo_String (item, kCellTagKey, buf, true);
    }

    /** Parses an item's cell tag, or {-1, -1} if it has none. */
    std::pair<int, int> readTag (const ReaperFunctions& f, MediaItem* item)
    {
        if (f.getSetMediaItemInfo_String == nullptr)
            return { -1, -1 };
        char buf[64] {};
        if (! f.getSetMediaItemInfo_String (item, kCellTagKey, buf, false))
            return { -1, -1 };
        const juce::String tag (buf);
        if (! tag.containsChar (':'))
            return { -1, -1 };
        const int track = tag.upToFirstOccurrenceOf (":", false, false).getIntValue();
        const int row = tag.fromFirstOccurrenceOf (":", false, false).getIntValue();
        return (track >= 0 && row >= 0) ? std::make_pair (track, row) : std::make_pair (-1, -1);
    }
}

double ReaperCellSync::slotStartBeats (int track, int row) noexcept
{
    return kShadowAreaStartBeats + (static_cast<double> (track) * kRowStride + static_cast<double> (row)) * kSlotWidthBeats;
}

double ReaperCellSync::itemStartQn (const ReaperFunctions& f, MediaItem* item, int track, int row)
{
    // Where the item actually is now, not where it was created: REAPER
    // stores item positions in seconds, so a tempo change earlier in the
    // project moves the item in quarter-note terms.
    if (f.getMediaItemInfo_Value != nullptr && f.timeMap2_timeToBeats != nullptr)
    {
        const double posSec = f.getMediaItemInfo_Value (item, "D_POSITION");
        int measure = 0, cml = 0, cdenom = 0;
        double fullbeats = 0.0;
        f.timeMap2_timeToBeats (nullptr, posSec, &measure, &cml, &fullbeats, &cdenom);
        return fullbeats;
    }
    return slotStartBeats (track, row);
}

MediaTrack* ReaperCellSync::findShadowTrack (const ReaperFunctions& f, ReaProject* proj)
{
    if (shadowTrack_ != nullptr
        && (f.validatePtr2 == nullptr || f.validatePtr2 (proj, shadowTrack_, "MediaTrack*")))
        return shadowTrack_;

    shadowTrack_ = nullptr;
    for (const auto& t : TrackRegistry::listTracks (f, proj))
    {
        if (t.name == kShadowTrackName)
        {
            shadowTrack_ = t.track;
            break;
        }
    }
    return shadowTrack_;
}

MediaTrack* ReaperCellSync::ensureShadowTrack (const ReaperFunctions& f, ReaProject* proj)
{
    if (auto* existing = findShadowTrack (f, proj))
        return existing;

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

    relinkOnce (f, proj);

    auto* shadow = ensureShadowTrack (f, proj);
    if (shadow == nullptr)
        return nullptr;

    const auto key = std::make_pair (track, row);
    if (auto* existing = findItem (f, proj, track, row); existing != nullptr && f.deleteTrackMediaItem != nullptr)
        f.deleteTrackMediaItem (shadow, existing);
    shadowItems_.erase (key);

    const double startQn = slotStartBeats (track, row);
    const double endQn = startQn + juce::jmax (0.25, lengthBeats);
    const bool qnMode = true;
    auto* item = f.createNewMIDIItemInProj (shadow, startQn, endQn, &qnMode);
    if (item == nullptr)
        return nullptr;

    shadowItems_[key] = item;
    tagItem (f, item, track, row);

    auto* take = f.getActiveTake (item);
    if (take == nullptr)
        return nullptr;

    for (const auto& n : notes)
    {
        const double startPpq = MidiItemUnits::projQnToTakePpq (f, take, startQn + n.startBeat);
        const double endPpq = MidiItemUnits::projQnToTakePpq (f, take, startQn + n.endBeat());
        f.midi_insertNote (take, false, false, startPpq, endPpq, n.channel, n.pitch, n.velocity, nullptr);
    }

    return take;
}

MediaItem* ReaperCellSync::findItem (const ReaperFunctions& f, ReaProject* proj, int track, int row) const
{
    const auto it = shadowItems_.find (std::make_pair (track, row));
    if (it == shadowItems_.end())
        return nullptr;

    // The user may have deleted it in REAPER since we cached it.
    if (f.validatePtr2 != nullptr && ! f.validatePtr2 (proj, it->second, "MediaItem*"))
        return nullptr;

    return it->second;
}

void ReaperCellSync::relinkOnce (const ReaperFunctions& f, ReaProject* proj)
{
    if (relinked_ || f.countTrackMediaItems == nullptr || f.getTrackMediaItem == nullptr
        || f.getSetMediaItemInfo_String == nullptr)
        return;
    relinked_ = true;

    auto* shadow = findShadowTrack (f, proj);
    if (shadow == nullptr)
        return;

    std::vector<MediaItem*> duplicates;
    const int numItems = f.countTrackMediaItems (shadow);
    for (int i = 0; i < numItems; ++i)
    {
        auto* item = f.getTrackMediaItem (shadow, i);
        if (item == nullptr)
            continue;

        const auto key = readTag (f, item);
        if (key.first < 0)
            continue; // untagged (e.g. from an older build) - left alone

        if (shadowItems_.count (key) == 0)
            shadowItems_[key] = item;
        else
            duplicates.push_back (item);
    }

    // Two items claiming one cell can only be leftovers; keep the first.
    if (f.deleteTrackMediaItem != nullptr)
        for (auto* d : duplicates)
            f.deleteTrackMediaItem (shadow, d);
}

std::vector<MidiNote> ReaperCellSync::readNotesFromItem (const ReaperFunctions& f, ReaProject* proj, int track, int row) const
{
    std::vector<MidiNote> result;

    auto* item = findItem (f, proj, track, row);
    if (item == nullptr || f.getActiveTake == nullptr || f.midi_countEvts == nullptr || f.midi_getNote == nullptr)
        return result;

    auto* take = f.getActiveTake (item);
    if (take == nullptr)
        return result;

    const double startQn = itemStartQn (f, item, track, row);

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
        n.startBeat = juce::jmax (0.0, MidiItemUnits::takePpqToProjQn (f, take, startPpq) - startQn);
        n.lengthBeats = juce::jmax (1.0e-6, MidiItemUnits::takePpqToProjQn (f, take, endPpq) - startQn - n.startBeat);
        result.push_back (n);
    }

    return result;
}

void ReaperCellSync::openNativeEditor (const ReaperFunctions& f, ReaProject* proj, int track, int row) const
{
    auto* item = findItem (f, proj, track, row);
    if (item == nullptr
        || f.selectAllMediaItems == nullptr || f.setMediaItemSelected == nullptr || f.main_OnCommand == nullptr)
        return;

    f.selectAllMediaItems (proj, false);
    f.setMediaItemSelected (item, true);
    f.main_OnCommand (40153, 0); // "Item properties: Open in built-in MIDI editor"
}

bool ReaperCellSync::hasItem (const ReaperFunctions& f, ReaProject* proj, int track, int row) const
{
    return findItem (f, proj, track, row) != nullptr;
}

} // namespace reaperlooper
