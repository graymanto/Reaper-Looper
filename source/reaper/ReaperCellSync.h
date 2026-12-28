#pragma once

#include "ReaperFunctions.h"
#include "../core/model/MidiNote.h"
#include <map>
#include <vector>

namespace reaperlooper
{

/**
 * REAPER-native cell editing (the second half of Phase 5's dual-mode
 * design - see the plan). Each cell that uses this mode is backed by a
 * real MediaItem/MIDI take living on one shared "shadow" holding track,
 * created lazily on first use, muted, and positioned far outside any
 * realistic project's visible timeline (see slotStartBeats()) so it never
 * clutters the arrangement a user is actually looking at.
 *
 * Two distinct coordinate systems matter here - see ReaperFunctions.h's
 * MIDI items section for the full explanation. In short:
 *  - Project positions (where a cell's shadow item sits, and what
 *    MidiNote::startBeat already means) are quarter notes.
 *  - MIDI_InsertNote/MIDI_GetNote's ppq positions are TAKE-RELATIVE MIDI
 *    TICKS. Converting between the two needs a trip through project time
 *    in seconds (midi_getPPQPosFromProjTime/midi_getProjTimeFromPPQPos +
 *    timeMap_QNToTime/timeMap2_timeToBeats) - there is no direct
 *    ticks<->quarter-notes formula being assumed anywhere in this file.
 *
 * Each (track, row) cell gets one deterministic, non-overlapping time slot
 * on the shadow track - no position bookkeeping needed beyond a formula.
 *
 * Each shadow item is tagged with its cell ("P_EXT:ReaperLooperCell" =
 * "track:row"), which REAPER saves in the project with the item itself.
 * relinkOnce() rebuilds the (track, row) -> item map from those tags, so
 * a reopened project finds its existing items instead of orphaning them.
 * Cached item pointers are re-validated (ValidatePtr2) before every use,
 * so an item the user deleted in REAPER reads as "no item" rather than
 * a dangling pointer.
 *
 * Known limitation: the tags are keyed by grid position, so they'd go
 * stale if cells could be moved - fine while the grid can't reorder.
 */
class ReaperCellSync
{
public:
    /** Deletes any existing shadow item for (track, row) and creates a fresh one containing `notes`. Returns the new take, or nullptr on failure / not connected. */
    MediaItem_Take* syncNotesToItem (const ReaperFunctions& f, ReaProject* proj, int track, int row,
                                      const std::vector<MidiNote>& notes, double lengthBeats);

    /** Reads back the notes currently in (track, row)'s shadow item. Empty if none exists yet - call syncNotesToItem() first. */
    std::vector<MidiNote> readNotesFromItem (const ReaperFunctions& f, ReaProject* proj, int track, int row) const;

    /** Selects (track, row)'s shadow item (deselecting everything else) and asks REAPER to open its native MIDI editor on it. No-op if no item exists yet. */
    void openNativeEditor (const ReaperFunctions& f, ReaProject* proj, int track, int row) const;

    bool hasItem (const ReaperFunctions& f, ReaProject* proj, int track, int row) const;

    /** Rebuilds the cell -> item map from the tags on the shadow track's existing items. Does the scan once per instance; later calls are no-ops. Never creates the shadow track. */
    void relinkOnce (const ReaperFunctions& f, ReaProject* proj);

private:
    MediaTrack* findShadowTrack (const ReaperFunctions& f, ReaProject* proj);
    MediaTrack* ensureShadowTrack (const ReaperFunctions& f, ReaProject* proj);
    MediaItem* findItem (const ReaperFunctions& f, ReaProject* proj, int track, int row) const;
    static double slotStartBeats (int track, int row) noexcept;
    static double itemStartQn (const ReaperFunctions& f, MediaItem* item, int track, int row);

    MediaTrack* shadowTrack_ { nullptr };
    std::map<std::pair<int, int>, MediaItem*> shadowItems_;
    bool relinked_ { false };
};

} // namespace reaperlooper
