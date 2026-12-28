#pragma once

#include "sdk/ReaperForwardDecls.h"

namespace reaperlooper
{

/**
 * A plain struct of REAPER API function pointers, matching exactly the
 * subset resolved via ReaperApiWantList.h.
 *
 * This is the seam that makes the rest of the adapter layer
 * (TransportBridge, TrackRegistry, TrackRouter) testable without a running
 * REAPER instance: production code gets a populated one from
 * ReaperApi::getFunctions() (itself filled in by fromGlobalApi() once
 * connected), while tests construct one directly and point its members at
 * fake implementations. None of those adapter namespaces call the global
 * ::FunctionName symbols directly - they only ever go through a
 * ReaperFunctions reference, matching the plan's verification approach.
 *
 * Every member defaults to nullptr; every adapter function must check
 * before calling (a default-constructed ReaperFunctions{} is exactly what
 * "not connected to REAPER" looks like).
 */
struct ReaperFunctions
{
    //==============================================================================
    // Transport / tempo map

    double (*getPlayPosition2Ex) (ReaProject*) = nullptr;
    int (*getPlayStateEx) (ReaProject*) = nullptr;
    double (*timeMap2_timeToBeats) (ReaProject*, double, int*, int*, double*, int*) = nullptr;
    double (*timeMap_getMeasureInfo) (ReaProject*, int, double*, double*, int*, int*, double*) = nullptr;
    double (*master_getTempo)() = nullptr;
    void (*csurf_onPlay)() = nullptr;
    void (*csurf_onStop)() = nullptr;
    void (*csurf_onRecord)() = nullptr;

    //==============================================================================
    // Tracks

    int (*countTracks) (ReaProject*) = nullptr;
    MediaTrack* (*getTrack) (ReaProject*, int) = nullptr;
    bool (*getSetMediaTrackInfo_String) (MediaTrack*, const char*, char*, bool) = nullptr;
    void* (*getSetMediaTrackInfo) (MediaTrack*, const char*, void*) = nullptr;
    void (*insertTrackAtIndex) (int, bool) = nullptr;
    void (*colorFromNative) (int, int*, int*, int*) = nullptr;
    int (*colorToNative) (int, int, int) = nullptr;

    //==============================================================================
    // Routing (sends)

    int (*createTrackSend) (MediaTrack*, MediaTrack*) = nullptr;
    bool (*removeTrackSend) (MediaTrack*, int, int) = nullptr;
    int (*getTrackNumSends) (MediaTrack*, int) = nullptr;
    void* (*getSetTrackSendInfo) (MediaTrack*, int, int, const char*, void*) = nullptr;
    bool (*setTrackSendInfo_Value) (MediaTrack*, int, int, const char*, double) = nullptr;
    double (*getTrackSendInfo_Value) (MediaTrack*, int, int, const char*) = nullptr;

    //==============================================================================
    // Undo

    void (*undo_beginBlock2) (ReaProject*) = nullptr;
    void (*undo_endBlock2) (ReaProject*, const char*, int) = nullptr;

    //==============================================================================
    // MIDI items/takes (Phase 5: REAPER-native cell editing)
    //
    // Two distinct coordinate systems are in play here, deliberately kept
    // separate rather than assumed interchangeable (see ReaperCellSync's
    // doc comment for why that distinction matters):
    //  - createNewMIDIItemInProj's start/end (with qn=true) and
    //    timeMap_QNToTime/timeMap2_timeToBeats's fullbeats are PROJECT
    //    quarter notes - the same unit Session/Track already use.
    //  - MIDI_InsertNote/MIDI_GetNote's ppq positions are TAKE-RELATIVE
    //    MIDI TICKS (not quarter notes - REAPER's own ticks-per-quarter-note
    //    preference, often 960), converted via midi_getPPQPosFromProjTime/
    //    midi_getProjTimeFromPPQPos (themselves routed through project TIME
    //    in seconds, not QN directly).

    MediaItem* (*createNewMIDIItemInProj) (MediaTrack*, double, double, const bool*) = nullptr;
    bool (*deleteTrackMediaItem) (MediaTrack*, MediaItem*) = nullptr;
    MediaItem_Take* (*getActiveTake) (MediaItem*) = nullptr;
    bool (*midi_insertNote) (MediaItem_Take*, bool, bool, double, double, int, int, int, const bool*) = nullptr;
    int (*midi_countEvts) (MediaItem_Take*, int*, int*, int*) = nullptr;
    bool (*midi_getNote) (MediaItem_Take*, int, bool*, bool*, double*, double*, int*, int*, int*) = nullptr;
    double (*midi_getPPQPosFromProjTime) (MediaItem_Take*, double) = nullptr;
    double (*midi_getProjTimeFromPPQPos) (MediaItem_Take*, double) = nullptr;
    double (*timeMap_QNToTime) (double) = nullptr;
    void (*setMediaItemSelected) (MediaItem*, bool) = nullptr;
    void (*selectAllMediaItems) (ReaProject*, bool) = nullptr;
    void (*main_OnCommand) (int, int) = nullptr;

    // Relinking shadow items after a project reload (see ReaperCellSync).
    int (*countTrackMediaItems) (MediaTrack*) = nullptr;
    MediaItem* (*getTrackMediaItem) (MediaTrack*, int) = nullptr;
    bool (*getSetMediaItemInfo_String) (MediaItem*, const char*, char*, bool) = nullptr;
    double (*getMediaItemInfo_Value) (MediaItem*, const char*) = nullptr; ///< e.g. D_POSITION, in project seconds.
    bool (*validatePtr2) (ReaProject*, void*, const char*) = nullptr;

    // Record Performance (writing a take onto the timeline).
    bool (*getSetMediaItemTakeInfo_String) (MediaItem_Take*, const char*, char*, bool) = nullptr;
    void (*updateArrange)() = nullptr;

    // Audio clips: REAPER's realtime time-stretch/pitch-shift engine.
    IReaperPitchShift* (*reaperGetPitchShiftAPI) (int) = nullptr;

    // Record Performance for audio clips: real audio items on the timeline.
    MediaItem* (*addMediaItemToTrack) (MediaTrack*) = nullptr;
    MediaItem_Take* (*addTakeToMediaItem) (MediaItem*) = nullptr;
    PCM_source* (*pcm_Source_CreateFromFile) (const char*) = nullptr;
    bool (*setMediaItemTake_Source) (MediaItem_Take*, PCM_source*) = nullptr;
    bool (*setMediaItemInfo_Value) (MediaItem*, const char*, double) = nullptr;
    bool (*setMediaItemTakeInfo_Value) (MediaItem_Take*, const char*, double) = nullptr;

    //==============================================================================
    /** Production use: populates every member from the resolved global REAPER API symbols. */
    static ReaperFunctions fromGlobalApi();
};

} // namespace reaperlooper
