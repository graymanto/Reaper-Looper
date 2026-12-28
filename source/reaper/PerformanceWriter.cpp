#include "PerformanceWriter.h"
#include "MidiItemUnits.h"
#include "TrackRouter.h"
#include "../core/engine/MidiOutputMerger.h"

namespace reaperlooper::PerformanceWriter
{

namespace
{
    double tempoAt (const ReaperFunctions& f, ReaProject* proj, double timeSec)
    {
        if (f.timeMap2_timeToBeats == nullptr || f.timeMap_getMeasureInfo == nullptr)
            return f.master_getTempo != nullptr ? f.master_getTempo() : 120.0;
        int measure = 0, cml = 0, cdenom = 0;
        double fullbeats = 0.0;
        f.timeMap2_timeToBeats (proj, timeSec, &measure, &cml, &fullbeats, &cdenom);
        double qnStart = 0.0, qnEnd = 0.0, tempo = 0.0;
        int num = 0, denom = 0;
        f.timeMap_getMeasureInfo (proj, measure, &qnStart, &qnEnd, &num, &denom, &tempo);
        return tempo > 0.0 ? tempo : 120.0;
    }

    bool writeAudioSegment (const ReaperFunctions& f, ReaProject* proj, MediaTrack* dest, const RecordedSegment& seg)
    {
        if (f.addMediaItemToTrack == nullptr || f.addTakeToMediaItem == nullptr || f.pcm_Source_CreateFromFile == nullptr
            || f.setMediaItemTake_Source == nullptr || f.setMediaItemInfo_Value == nullptr
            || f.setMediaItemTakeInfo_Value == nullptr || seg.audioPath.isEmpty() || seg.originalBpm <= 0.0)
            return false;

        auto* src = f.pcm_Source_CreateFromFile (seg.audioPath.toRawUTF8());
        if (src == nullptr)
            return false; // file gone

        auto* item = f.addMediaItemToTrack (dest);
        auto* tk = item != nullptr ? f.addTakeToMediaItem (item) : nullptr;
        if (tk == nullptr)
            return false;
        f.setMediaItemTake_Source (tk, src); // the take owns the source now

        const double startSec = f.timeMap_QNToTime (seg.startQn);
        const double endSec = f.timeMap_QNToTime (seg.endQn);
        f.setMediaItemInfo_Value (item, "D_POSITION", startSec);
        f.setMediaItemInfo_Value (item, "D_LENGTH", juce::jmax (0.001, endSec - startSec));
        f.setMediaItemInfo_Value (item, "B_LOOPSRC", 1.0);

        f.setMediaItemTakeInfo_Value (tk, "D_PLAYRATE", tempoAt (f, proj, startSec) / seg.originalBpm);
        f.setMediaItemTakeInfo_Value (tk, "B_PPITCH", 1.0);
        f.setMediaItemTakeInfo_Value (tk, "D_STARTOFFS", seg.sourceStartBeat * 60.0 / seg.originalBpm); // source seconds

        if (seg.clipName.isNotEmpty() && f.getSetMediaItemTakeInfo_String != nullptr)
        {
            char buf[256] {};
            seg.clipName.copyToUTF8 (buf, sizeof (buf));
            f.getSetMediaItemTakeInfo_String (tk, "P_NAME", buf, true);
        }
        return true;
    }
}

Result writeTake (const ReaperFunctions& f, ReaProject* proj, MediaTrack* hostTrack, const PerformanceTake& take)
{
    Result result;
    if (take.isEmpty() || hostTrack == nullptr || f.createNewMIDIItemInProj == nullptr || f.getActiveTake == nullptr
        || f.midi_insertNote == nullptr || f.timeMap_QNToTime == nullptr || f.midi_getPPQPosFromProjTime == nullptr
        || f.undo_beginBlock2 == nullptr || f.undo_endBlock2 == nullptr)
        return result;

    f.undo_beginBlock2 (proj);

    for (const auto& seg : take.segments)
    {
        const int channel = MidiOutputMerger::channelForColumn (seg.column);
        auto* dest = TrackRouter::destinationForChannel (f, hostTrack, channel);
        if (dest == nullptr)
        {
            ++result.segmentsUnrouted;
            continue;
        }

        if (seg.isAudio)
        {
            if (writeAudioSegment (f, proj, dest, seg))
                ++result.itemsCreated;
            continue;
        }

        const bool qnMode = true;
        auto* item = f.createNewMIDIItemInProj (dest, seg.startQn, seg.endQn, &qnMode);
        if (item == nullptr)
            continue;
        auto* tk = f.getActiveTake (item);
        if (tk == nullptr)
            continue;

        if (seg.clipName.isNotEmpty() && f.getSetMediaItemTakeInfo_String != nullptr)
        {
            char buf[256] {};
            seg.clipName.copyToUTF8 (buf, sizeof (buf));
            f.getSetMediaItemTakeInfo_String (tk, "P_NAME", buf, true);
        }

        for (const auto& n : seg.notes)
        {
            const double startPpq = MidiItemUnits::projQnToTakePpq (f, tk, n.startQn);
            const double endPpq = MidiItemUnits::projQnToTakePpq (f, tk, juce::jmin (n.endQn, seg.endQn));
            f.midi_insertNote (tk, false, false, startPpq, endPpq, channel, n.pitch, n.velocity, nullptr);
        }

        ++result.itemsCreated;
    }

    f.undo_endBlock2 (proj, "ReaperLooper: record performance", -1);
    if (f.updateArrange != nullptr)
        f.updateArrange();

    return result;
}

} // namespace reaperlooper::PerformanceWriter
