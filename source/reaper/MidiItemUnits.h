#pragma once

#include "ReaperFunctions.h"

namespace reaperlooper::MidiItemUnits
{

/**
 * Project quarter notes <-> a take's own MIDI ticks. MIDI_InsertNote and
 * MIDI_GetNote use take-relative ticks, not quarter notes; the only
 * correct conversion goes through project time in seconds, which REAPER's
 * tempo map owns. See ReaperFunctions.h's MIDI items section.
 */
inline double projQnToTakePpq (const ReaperFunctions& f, MediaItem_Take* take, double projQn)
{
    return f.midi_getPPQPosFromProjTime (take, f.timeMap_QNToTime (projQn));
}

inline double takePpqToProjQn (const ReaperFunctions& f, MediaItem_Take* take, double ppq)
{
    const double timeSec = f.midi_getProjTimeFromPPQPos (take, ppq);
    int measure = 0, cml = 0, cdenom = 0;
    double fullbeats = 0.0;
    f.timeMap2_timeToBeats (nullptr, timeSec, &measure, &cml, &fullbeats, &cdenom);
    return fullbeats;
}

} // namespace reaperlooper::MidiItemUnits
