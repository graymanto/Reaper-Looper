#pragma once

#include "reaper/ReaperFunctions.h"
#include <juce_core/juce_core.h>
#include <algorithm>
#include <map>
#include <memory>
#include <vector>

/**
 * A minimal fake REAPER project, used to unit-test TrackRegistry and
 * TrackRouter without a running REAPER instance - per the plan's
 * verification approach ("inject a mock REAPER function-pointer table").
 *
 * MediaTrack/ReaProject are opaque, never-defined types everywhere in
 * production code (including here) - never dereferenced as themselves,
 * only ever passed around as handles. That makes it safe to hand out
 * `reinterpret_cast`ed pointers to our own FakeTrack struct as MediaTrack*:
 * nothing anywhere ever casts them back to any OTHER type, so there is no
 * aliasing violation in practice, only in principle. toHandle()/fromHandle()
 * are the only places the cast happens, keeping that assumption contained.
 */
namespace FakeReaper
{

struct FakeSend
{
    MediaTrack* dest { nullptr };
    double srcChan { 0.0 };   ///< I_SRCCHAN as last set via setTrackSendInfo_Value.
    int midiFlags { 31 };     ///< I_MIDIFLAGS; 31 = "MIDI send disabled", REAPER's real default for a fresh send.
};

struct FakeTrack
{
    juce::String name;
    int customColour { 0 };   ///< Raw I_CUSTOMCOLOR value; 0 = unset.
    bool muted { false };     ///< B_MUTE.
    int numChannels { 2 };    ///< I_NCHAN.
    std::vector<FakeSend> sends;
};

/** A note as stored by the fake, in the fake's (deliberately trivial - see midi_getPPQPosFromProjTime below) ppq units. */
struct FakeNote
{
    bool selected { false };
    bool muted { false };
    double startPpq { 0.0 };
    double endPpq { 0.0 };
    int chan { 0 };
    int pitch { 0 };
    int vel { 0 };
};

struct FakeTake
{
    std::vector<FakeNote> notes;
    juce::String name;
    juce::String sourcePath;               ///< Set by setMediaItemTake_Source (audio takes).
    std::map<juce::String, double> values; ///< setMediaItemTakeInfo_Value
};

/** What pcm_Source_CreateFromFile hands out: just remembers its path. */
struct FakeSource { juce::String path; };

struct FakeItem
{
    FakeTrack* track { nullptr };
    double startQn { 0.0 };
    double endQn { 0.0 };
    std::unique_ptr<FakeTake> take { std::make_unique<FakeTake>() };
    std::map<juce::String, juce::String> ext; ///< P_EXT:* strings, keyed by the full parameter name.
    std::map<juce::String, double> values;    ///< setMediaItemInfo_Value
};

struct World
{
    std::vector<std::unique_ptr<FakeTrack>> tracks;
    std::vector<std::unique_ptr<FakeItem>> items;
    std::vector<std::unique_ptr<FakeSource>> sources;
    juce::StringArray missingFiles; ///< pcm_Source_CreateFromFile fails for these.
    int undoBeginCount { 0 };
    int undoEndCount { 0 };
    juce::String lastUndoDescription;

    int selectAllCalls { 0 };
    MediaItem* lastSelectedItem { nullptr };
    bool lastSelectedValue { false };
    int mainOnCommandCalls { 0 };
    int lastCommandId { -1 };
    int updateArrangeCalls { 0 };
    int lastUndoFlags { 0 };

    FakeTrack* addTrack (juce::String name = {})
    {
        tracks.push_back (std::make_unique<FakeTrack>());
        tracks.back()->name = std::move (name);
        return tracks.back().get();
    }
};

/** Test-local fake REAPER state - call reset() at the top of every TEST_CASE that uses it. */
inline World& world() { static World w; return w; }
inline void reset() { world() = World(); }

inline MediaTrack* toHandle (FakeTrack* t) { return reinterpret_cast<MediaTrack*> (t); }
inline FakeTrack* fromHandle (MediaTrack* t) { return reinterpret_cast<FakeTrack*> (t); }
inline MediaItem* toHandle (FakeItem* i) { return reinterpret_cast<MediaItem*> (i); }
inline FakeItem* fromHandle (MediaItem* i) { return reinterpret_cast<FakeItem*> (i); }
inline MediaItem_Take* toHandle (FakeTake* t) { return reinterpret_cast<MediaItem_Take*> (t); }
inline FakeTake* fromHandle (MediaItem_Take* t) { return reinterpret_cast<FakeTake*> (t); }

//==============================================================================
// Fakes matching ReaperFunctions' member signatures exactly.

inline int countTracks (ReaProject*) { return static_cast<int> (world().tracks.size()); }

inline MediaTrack* getTrack (ReaProject*, int idx)
{
    auto& w = world();
    return (idx >= 0 && idx < static_cast<int> (w.tracks.size()))
        ? toHandle (w.tracks[static_cast<size_t> (idx)].get())
        : nullptr;
}

inline bool getSetMediaTrackInfo_String (MediaTrack* tr, const char* parm, char* buf, bool set)
{
    auto* t = fromHandle (tr);
    if (t == nullptr || juce::String (parm) != "P_NAME")
        return false;

    if (set)
        t->name = juce::String (buf);
    else
        t->name.copyToUTF8 (buf, 256);

    return true;
}

inline void* getSetMediaTrackInfo (MediaTrack* tr, const char* parm, void* setNewValue)
{
    auto* t = fromHandle (tr);
    if (t == nullptr)
        return nullptr;

    const juce::String p (parm);

    if (p == "I_CUSTOMCOLOR")
    {
        if (setNewValue != nullptr)
            t->customColour = *static_cast<int*> (setNewValue);
        return &t->customColour;
    }

    if (p == "I_NCHAN")
    {
        if (setNewValue != nullptr)
            t->numChannels = *static_cast<int*> (setNewValue);
        return &t->numChannels;
    }

    if (p == "B_MUTE")
    {
        if (setNewValue != nullptr)
            t->muted = *static_cast<bool*> (setNewValue);
        return &t->muted;
    }

    return nullptr;
}

inline void insertTrackAtIndex (int idx, bool /*wantDefaults*/)
{
    auto& w = world();
    const auto clamped = juce::jlimit (0, static_cast<int> (w.tracks.size()), idx);
    w.tracks.insert (w.tracks.begin() + clamped, std::make_unique<FakeTrack>());
}

inline void colorFromNative (int col, int* r, int* g, int* b)
{
    if (r != nullptr) *r = (col >> 16) & 0xFF;
    if (g != nullptr) *g = (col >> 8) & 0xFF;
    if (b != nullptr) *b = col & 0xFF;
}

inline int colorToNative (int r, int g, int b) { return (r << 16) | (g << 8) | b; }

inline int getTrackNumSends (MediaTrack* tr, int category)
{
    auto* t = fromHandle (tr);
    return (t != nullptr && category == 0) ? static_cast<int> (t->sends.size()) : 0;
}

inline void* getSetTrackSendInfo (MediaTrack* tr, int category, int idx, const char* parm, void* setNewValue)
{
    auto* t = fromHandle (tr);
    if (t == nullptr || category != 0 || idx < 0 || idx >= static_cast<int> (t->sends.size()))
        return nullptr;

    if (juce::String (parm) == "P_DESTTRACK" && setNewValue == nullptr) // read-only in practice
        return t->sends[static_cast<size_t> (idx)].dest;

    return nullptr;
}

inline bool setTrackSendInfo_Value (MediaTrack* tr, int category, int idx, const char* parm, double value)
{
    auto* t = fromHandle (tr);
    if (t == nullptr || category != 0 || idx < 0 || idx >= static_cast<int> (t->sends.size()))
        return false;

    const juce::String p (parm);
    auto& send = t->sends[static_cast<size_t> (idx)];
    if (p == "I_SRCCHAN") { send.srcChan = value; return true; }
    if (p == "I_MIDIFLAGS") { send.midiFlags = static_cast<int> (value); return true; }
    if (p == "I_DSTCHAN") return true;
    return false;
}

inline double getTrackSendInfo_Value (MediaTrack* tr, int category, int idx, const char* parm)
{
    auto* t = fromHandle (tr);
    if (t == nullptr || category != 0 || idx < 0 || idx >= static_cast<int> (t->sends.size()))
        return 0.0;
    const juce::String p (parm);
    if (p == "I_MIDIFLAGS") return t->sends[static_cast<size_t> (idx)].midiFlags;
    if (p == "I_SRCCHAN") return t->sends[static_cast<size_t> (idx)].srcChan;
    return 0.0;
}

inline bool getSetMediaItemTakeInfo_String (MediaItem_Take* tk, const char* parm, char* buf, bool set)
{
    auto* t = fromHandle (tk);
    if (t == nullptr || juce::String (parm) != "P_NAME")
        return false;
    if (set) t->name = juce::String (buf);
    else t->name.copyToUTF8 (buf, 256);
    return true;
}

inline void updateArrange() { ++world().updateArrangeCalls; }

inline int createTrackSend (MediaTrack* src, MediaTrack* dest)
{
    auto* t = fromHandle (src);
    if (t == nullptr)
        return -1;
    t->sends.push_back ({ dest, 0.0, 31 });
    return static_cast<int> (t->sends.size()) - 1;
}

inline bool removeTrackSend (MediaTrack* tr, int category, int idx)
{
    auto* t = fromHandle (tr);
    if (t == nullptr || category != 0 || idx < 0 || idx >= static_cast<int> (t->sends.size()))
        return false;
    t->sends.erase (t->sends.begin() + idx);
    return true;
}

inline MediaItem* createNewMIDIItemInProj (MediaTrack* tr, double start, double end, const bool* /*qn - tests always mean qn=true*/)
{
    auto item = std::make_unique<FakeItem>();
    item->track = fromHandle (tr);
    item->startQn = start;
    item->endQn = end;
    auto* raw = item.get();
    world().items.push_back (std::move (item));
    return toHandle (raw);
}

inline bool deleteTrackMediaItem (MediaTrack*, MediaItem* it)
{
    auto& items = world().items;
    auto* target = fromHandle (it);
    const auto iter = std::find_if (items.begin(), items.end(), [target] (const auto& p) { return p.get() == target; });
    if (iter == items.end())
        return false;
    items.erase (iter);
    return true;
}

inline MediaItem_Take* getActiveTake (MediaItem* it)
{
    auto* fi = fromHandle (it);
    return fi != nullptr ? toHandle (fi->take.get()) : nullptr;
}

inline bool midi_insertNote (MediaItem_Take* take, bool selected, bool muted, double startPpq, double endPpq,
                              int chan, int pitch, int vel, const bool* /*noSort*/)
{
    auto* t = fromHandle (take);
    if (t == nullptr)
        return false;
    t->notes.push_back ({ selected, muted, startPpq, endPpq, chan, pitch, vel });
    return true;
}

inline int midi_countEvts (MediaItem_Take* take, int* notesOut, int* ccOut, int* textOut)
{
    auto* t = fromHandle (take);
    if (notesOut != nullptr) *notesOut = t != nullptr ? static_cast<int> (t->notes.size()) : 0;
    if (ccOut != nullptr) *ccOut = 0;
    if (textOut != nullptr) *textOut = 0;
    return 0;
}

inline bool midi_getNote (MediaItem_Take* take, int idx, bool* sel, bool* mut, double* startOut, double* endOut,
                           int* chanOut, int* pitchOut, int* velOut)
{
    auto* t = fromHandle (take);
    if (t == nullptr || idx < 0 || idx >= static_cast<int> (t->notes.size()))
        return false;

    const auto& n = t->notes[static_cast<size_t> (idx)];
    if (sel != nullptr) *sel = n.selected;
    if (mut != nullptr) *mut = n.muted;
    if (startOut != nullptr) *startOut = n.startPpq;
    if (endOut != nullptr) *endOut = n.endPpq;
    if (chanOut != nullptr) *chanOut = n.chan;
    if (pitchOut != nullptr) *pitchOut = n.pitch;
    if (velOut != nullptr) *velOut = n.vel;
    return true;
}

// Identity conversions: the fake deliberately does not model REAPER's real
// ticks-per-quarter-note scaling - ReaperCellSyncTests verifies the
// *orchestration* (slot allocation, create/delete/replace, round-tripping
// through whichever conversion is plugged in), not REAPER's own tempo-map
// arithmetic, which these calls exist specifically to delegate to REAPER
// rather than reimplement. Making the fake's "ticks" and "quarter notes"
// the same number keeps the orchestration tests' expected values simple
// without claiming to validate the real conversion.
inline double midi_getPPQPosFromProjTime (MediaItem_Take*, double time) { return time; }
inline double midi_getProjTimeFromPPQPos (MediaItem_Take*, double ppq) { return ppq; }
inline double timeMap_QNToTime (double qn) { return qn; }

inline double timeMap2_timeToBeats (ReaProject*, double time, int* measuresOut, int* cmlOut, double* fullbeatsOut, int* cdenomOut)
{
    if (measuresOut != nullptr) *measuresOut = 0;
    if (cmlOut != nullptr) *cmlOut = 4;
    if (fullbeatsOut != nullptr) *fullbeatsOut = time;
    if (cdenomOut != nullptr) *cdenomOut = 4;
    return 0.0;
}

inline void setMediaItemSelected (MediaItem* it, bool selected)
{
    auto& w = world();
    w.lastSelectedItem = it;
    w.lastSelectedValue = selected;
}

inline void selectAllMediaItems (ReaProject*, bool /*selected*/) { ++world().selectAllCalls; }

inline void main_OnCommand (int command, int /*flag*/)
{
    auto& w = world();
    ++w.mainOnCommandCalls;
    w.lastCommandId = command;
}

inline void undo_beginBlock2 (ReaProject*) { ++world().undoBeginCount; }

inline void undo_endBlock2 (ReaProject*, const char* desc, int flags)
{
    ++world().undoEndCount;
    world().lastUndoFlags = flags;
    world().lastUndoDescription = juce::String (desc);
}

inline FakeItem* findItem (MediaItem* it)
{
    auto* target = fromHandle (it);
    for (auto& p : world().items)
        if (p.get() == target)
            return p.get();
    return nullptr;
}

inline int countTrackMediaItems (MediaTrack* tr)
{
    auto* t = fromHandle (tr);
    return static_cast<int> (std::count_if (world().items.begin(), world().items.end(),
                                            [t] (const auto& i) { return i->track == t; }));
}

inline MediaItem* getTrackMediaItem (MediaTrack* tr, int idx)
{
    auto* t = fromHandle (tr);
    int n = 0;
    for (auto& i : world().items)
        if (i->track == t && n++ == idx)
            return toHandle (i.get());
    return nullptr;
}

inline bool getSetMediaItemInfo_String (MediaItem* it, const char* parm, char* buf, bool set)
{
    auto* item = findItem (it);
    const juce::String p (parm);
    if (item == nullptr || ! p.startsWith ("P_EXT:"))
        return false;

    if (set)
    {
        item->ext[p] = juce::String (buf);
        return true;
    }

    const auto found = item->ext.find (p);
    if (found == item->ext.end())
        return false;
    found->second.copyToUTF8 (buf, 64);
    return true;
}

/** Positions are "seconds" that equal quarter notes - same identity conversion as the rest of the fake. */
inline double getMediaItemInfo_Value (MediaItem* it, const char* parm)
{
    auto* item = findItem (it);
    return (item != nullptr && juce::String (parm) == "D_POSITION") ? item->startQn : 0.0;
}

inline bool validatePtr2 (ReaProject*, void* ptr, const char* type)
{
    const juce::String t (type);
    if (t == "MediaItem*")
        return findItem (static_cast<MediaItem*> (ptr)) != nullptr;
    if (t == "MediaTrack*")
        for (auto& tr : world().tracks)
            if (toHandle (tr.get()) == ptr)
                return true;
    return false;
}

inline MediaItem* addMediaItemToTrack (MediaTrack* tr)
{
    auto item = std::make_unique<FakeItem>();
    item->track = fromHandle (tr);
    auto* raw = item.get();
    world().items.push_back (std::move (item));
    return toHandle (raw);
}

inline MediaItem_Take* addTakeToMediaItem (MediaItem* it)
{
    auto* item = findItem (it);
    return item != nullptr ? toHandle (item->take.get()) : nullptr;
}

inline PCM_source* pcm_Source_CreateFromFile (const char* path)
{
    if (world().missingFiles.contains (juce::String (path)))
        return nullptr;
    world().sources.push_back (std::make_unique<FakeSource> (FakeSource { juce::String (path) }));
    return reinterpret_cast<PCM_source*> (world().sources.back().get());
}

inline bool setMediaItemTake_Source (MediaItem_Take* tk, PCM_source* src)
{
    auto* t = fromHandle (tk);
    if (t == nullptr || src == nullptr)
        return false;
    t->sourcePath = reinterpret_cast<FakeSource*> (src)->path;
    return true;
}

inline bool setMediaItemInfo_Value (MediaItem* it, const char* parm, double v)
{
    auto* item = findItem (it);
    if (item == nullptr)
        return false;
    item->values[juce::String (parm)] = v;
    return true;
}

inline bool setMediaItemTakeInfo_Value (MediaItem_Take* tk, const char* parm, double v)
{
    auto* t = fromHandle (tk);
    if (t == nullptr)
        return false;
    t->values[juce::String (parm)] = v;
    return true;
}

inline reaperlooper::ReaperFunctions makeFunctions()
{
    reaperlooper::ReaperFunctions f;
    f.countTracks = countTracks;
    f.getTrack = getTrack;
    f.getSetMediaTrackInfo_String = getSetMediaTrackInfo_String;
    f.getSetMediaTrackInfo = getSetMediaTrackInfo;
    f.insertTrackAtIndex = insertTrackAtIndex;
    f.colorFromNative = colorFromNative;
    f.colorToNative = colorToNative;
    f.getTrackNumSends = getTrackNumSends;
    f.getSetTrackSendInfo = getSetTrackSendInfo;
    f.setTrackSendInfo_Value = setTrackSendInfo_Value;
    f.createTrackSend = createTrackSend;
    f.removeTrackSend = removeTrackSend;
    f.undo_beginBlock2 = undo_beginBlock2;
    f.undo_endBlock2 = undo_endBlock2;
    f.createNewMIDIItemInProj = createNewMIDIItemInProj;
    f.deleteTrackMediaItem = deleteTrackMediaItem;
    f.getActiveTake = getActiveTake;
    f.midi_insertNote = midi_insertNote;
    f.midi_countEvts = midi_countEvts;
    f.midi_getNote = midi_getNote;
    f.midi_getPPQPosFromProjTime = midi_getPPQPosFromProjTime;
    f.midi_getProjTimeFromPPQPos = midi_getProjTimeFromPPQPos;
    f.timeMap_QNToTime = timeMap_QNToTime;
    f.timeMap2_timeToBeats = timeMap2_timeToBeats;
    f.setMediaItemSelected = setMediaItemSelected;
    f.selectAllMediaItems = selectAllMediaItems;
    f.main_OnCommand = main_OnCommand;
    f.countTrackMediaItems = countTrackMediaItems;
    f.getTrackMediaItem = getTrackMediaItem;
    f.getSetMediaItemInfo_String = getSetMediaItemInfo_String;
    f.getMediaItemInfo_Value = getMediaItemInfo_Value;
    f.validatePtr2 = validatePtr2;
    f.getTrackSendInfo_Value = getTrackSendInfo_Value;
    f.getSetMediaItemTakeInfo_String = getSetMediaItemTakeInfo_String;
    f.updateArrange = updateArrange;
    f.addMediaItemToTrack = addMediaItemToTrack;
    f.addTakeToMediaItem = addTakeToMediaItem;
    f.pcm_Source_CreateFromFile = pcm_Source_CreateFromFile;
    f.setMediaItemTake_Source = setMediaItemTake_Source;
    f.setMediaItemInfo_Value = setMediaItemInfo_Value;
    f.setMediaItemTakeInfo_Value = setMediaItemTakeInfo_Value;
    return f;
}

} // namespace FakeReaper
