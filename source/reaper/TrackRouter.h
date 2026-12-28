#pragma once

#include "ReaperFunctions.h"

namespace reaperlooper::TrackRouter
{

/** Main stereo pair + one stereo pair per column, for the first 16 columns. */
constexpr int kAudioChannelsNeeded = 2 + 2 * 16;

/**
 * Ensures a MIDI-only send exists from `sourceTrack` to `destTrack`,
 * filtered to `midiChannel` (1-16) - the "route a column onto a track"
 * gesture from the plan, implemented as one real REAPER send rather than
 * an internal routing table.
 *
 * Reuses an existing send between the two tracks if one is already there
 * (updating its channel filter) instead of creating a duplicate each time
 * the user re-points a column at the same track. The send also carries
 * the column's stereo audio output (audio clips): the plugin outputs
 * column N on channels 2N+3/2N+4 (after the main pair), so the source
 * track is widened to fit (kAudioChannelsNeeded). Columns past 16 have
 * no audio pair, and their sends carry MIDI only.
 *
 * Wrapped in a REAPER undo block. Returns the send index, or -1 on
 * failure / if `f` isn't connected / either track is null.
 */
int routeColumnToTrack (const ReaperFunctions& f, ReaProject* proj,
                        MediaTrack* sourceTrack, MediaTrack* destTrack, int midiChannel);

/** Removes the send created by routeColumnToTrack, if one exists. Wrapped in a REAPER undo block. */
void unroute (const ReaperFunctions& f, ReaProject* proj, MediaTrack* sourceTrack, MediaTrack* destTrack);

/**
 * The track that `midiChannel`'s column is routed to: the first MIDI send
 * from `sourceTrack` whose source-channel filter is that channel. nullptr
 * if none. This reads REAPER's real sends, so it stays right across
 * project reloads and edits made in REAPER's own routing window.
 */
MediaTrack* destinationForChannel (const ReaperFunctions& f, MediaTrack* sourceTrack, int midiChannel);

/** Index of an existing send from `sourceTrack` to `destTrack`, or -1 if none exists. Exposed for tests. */
int findExistingSend (const ReaperFunctions& f, MediaTrack* sourceTrack, MediaTrack* destTrack);

} // namespace reaperlooper::TrackRouter
