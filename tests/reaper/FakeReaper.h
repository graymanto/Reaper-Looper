#pragma once

#include "reaper/ReaperFunctions.h"
#include <juce_core/juce_core.h>
#include <algorithm>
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
};

struct FakeItem
{
    FakeTrack* track { nullptr };
    double startQn { 0.0 };
    double endQn { 0.0 };
    std::unique_ptr<FakeTake> take { std::make_unique<FakeTake>() };
};

struct World
{
    std::vector<std::unique_ptr<FakeTrack>> tracks;
    std::vector<std::unique_ptr<FakeItem>> items;
    int undoBeginCount { 0 };
    int undoEndCount { 0 };
    juce::String lastUndoDescription;

    int selectAllCalls { 0 };
    MediaItem* lastSelectedItem { nullptr };
    bool lastSelectedValue { false };
    int mainOnCommandCalls { 0 };
    int lastCommandId { -1 };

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
    return false;
}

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

inline void undo_endBlock2 (ReaProject*, const char* desc, int)
{
    ++world().undoEndCount;
    world().lastUndoDescription = juce::String (desc);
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
    return f;
}

} // namespace FakeReaper
