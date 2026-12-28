#pragma once

#include "ReaperFunctions.h"
#include "../core/engine/PerformanceRecorder.h"

namespace reaperlooper::PerformanceWriter
{

struct Result
{
    int itemsCreated { 0 };
    int segmentsUnrouted { 0 }; ///< Played in a column with no routed track - nowhere to put them.
};

/**
 * Writes a recorded take onto the timeline: one item per segment, on the
 * track that segment's column is routed to (TrackRouter::
 * destinationForChannel), spanning exactly when the clip played, named
 * after the clip.
 *  - MIDI clips become MIDI items; notes go on the column's channel -
 *    what the instrument actually received through the send.
 *  - Audio clips become audio items of the same file, looped, starting at
 *    the point in the loop where the clip was, with the playrate set from
 *    the project tempo at that point and pitch preserved (REAPER's own
 *    stretch). REAPER loops the whole file, so a clip whose loop length
 *    was set shorter or longer than its file will loop differently here.
 *
 * The whole take is one REAPER undo step. Message thread only.
 */
Result writeTake (const ReaperFunctions& f, ReaProject* proj, MediaTrack* hostTrack, const PerformanceTake& take);

} // namespace reaperlooper::PerformanceWriter
