#include "ReaperFunctions.h"
#include "ReaperApiWantList.h"
#include "sdk/reaper_plugin_functions.h"

namespace reaperlooper
{

ReaperFunctions ReaperFunctions::fromGlobalApi()
{
    ReaperFunctions f;

    f.getPlayPosition2Ex = ::GetPlayPosition2Ex;
    f.getPlayStateEx = ::GetPlayStateEx;
    f.timeMap2_timeToBeats = ::TimeMap2_timeToBeats;
    f.timeMap_getMeasureInfo = ::TimeMap_GetMeasureInfo;
    f.master_getTempo = ::Master_GetTempo;
    f.csurf_onPlay = ::CSurf_OnPlay;
    f.csurf_onStop = ::CSurf_OnStop;
    f.csurf_onRecord = ::CSurf_OnRecord;

    f.countTracks = ::CountTracks;
    f.getTrack = ::GetTrack;
    f.getSetMediaTrackInfo_String = ::GetSetMediaTrackInfo_String;
    f.getSetMediaTrackInfo = ::GetSetMediaTrackInfo;
    f.insertTrackAtIndex = ::InsertTrackAtIndex;
    f.colorFromNative = ::ColorFromNative;
    f.colorToNative = ::ColorToNative;

    f.createTrackSend = ::CreateTrackSend;
    f.removeTrackSend = ::RemoveTrackSend;
    f.getTrackNumSends = ::GetTrackNumSends;
    f.getSetTrackSendInfo = ::GetSetTrackSendInfo;
    f.setTrackSendInfo_Value = ::SetTrackSendInfo_Value;
    f.getTrackSendInfo_Value = ::GetTrackSendInfo_Value;

    f.undo_beginBlock2 = ::Undo_BeginBlock2;
    f.undo_endBlock2 = ::Undo_EndBlock2;

    f.createNewMIDIItemInProj = ::CreateNewMIDIItemInProj;
    f.deleteTrackMediaItem = ::DeleteTrackMediaItem;
    f.getActiveTake = ::GetActiveTake;
    f.midi_insertNote = ::MIDI_InsertNote;
    f.midi_countEvts = ::MIDI_CountEvts;
    f.midi_getNote = ::MIDI_GetNote;
    f.midi_getPPQPosFromProjTime = ::MIDI_GetPPQPosFromProjTime;
    f.midi_getProjTimeFromPPQPos = ::MIDI_GetProjTimeFromPPQPos;
    f.timeMap_QNToTime = ::TimeMap_QNToTime;
    f.setMediaItemSelected = ::SetMediaItemSelected;
    f.selectAllMediaItems = ::SelectAllMediaItems;
    f.main_OnCommand = ::Main_OnCommand;

    f.countTrackMediaItems = ::CountTrackMediaItems;
    f.getTrackMediaItem = ::GetTrackMediaItem;
    f.getSetMediaItemInfo_String = ::GetSetMediaItemInfo_String;
    f.getMediaItemInfo_Value = ::GetMediaItemInfo_Value;
    f.validatePtr2 = ::ValidatePtr2;

    f.getSetMediaItemTakeInfo_String = ::GetSetMediaItemTakeInfo_String;
    f.updateArrange = ::UpdateArrange;

    f.reaperGetPitchShiftAPI = ::ReaperGetPitchShiftAPI;

    f.addMediaItemToTrack = ::AddMediaItemToTrack;
    f.addTakeToMediaItem = ::AddTakeToMediaItem;
    f.pcm_Source_CreateFromFile = ::PCM_Source_CreateFromFile;
    f.setMediaItemTake_Source = ::SetMediaItemTake_Source;
    f.setMediaItemInfo_Value = ::SetMediaItemInfo_Value;
    f.setMediaItemTakeInfo_Value = ::SetMediaItemTakeInfo_Value;

    return f;
}

} // namespace reaperlooper
