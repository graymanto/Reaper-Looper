#pragma once

#include "../core/model/MidiNote.h"
#include "../core/model/Clip.h"
#include <memory>
#include <optional>
#include <juce_core/juce_core.h>
#include <vector>

namespace reaperlooper
{

/** One finished edit, ready to be applied to Session on the audio thread. */
struct ClipEditCommit
{
    int track { -1 };
    int row { -1 };
    std::vector<MidiNote> notes;
    double lengthBeats { 4.0 };
    juce::String name; ///< If non-empty, also renames the clip (e.g. from an imported file's name).

    /** If set, replaces the cell with this clip outright (e.g. an imported audio clip); notes/length are ignored. */
    std::unique_ptr<Clip> newClip;

    /** If set (and the cell holds an audio clip), changes its original tempo and loop length instead of notes. */
    std::optional<std::pair<double, double>> audioTempoAndLength;
};

/**
 * The commit path for BOTH cell-editing routes (Phase 5's dual mode):
 *  - the built-in PianoRollEditor, which edits an owned local copy of a
 *    clip's notes and pushes the finished result here on "Save & Close";
 *  - REAPER-native mode's "sync from REAPER" action, which reads a
 *    shadow item's current notes (ReaperCellSync::readNotesFromItem - a
 *    pure REAPER-API read, safe from the message thread) and pushes the
 *    result here too.
 *
 * Separate from UiEventQueue because a commit carries a note vector,
 * which doesn't fit that queue's deliberately tiny, fixed-size Event
 * struct. Applying a commit still means replacing a Track's clip, so it's
 * still something only the audio thread should do - see UiEventQueue's
 * doc comment for why (the same reasoning applies here unchanged).
 */
class ClipEditCommitQueue
{
public:
    void push (ClipEditCommit c)
    {
        const juce::ScopedLock sl (lock_);
        pending_.push_back (std::move (c));
    }

    std::vector<ClipEditCommit> drain()
    {
        const juce::ScopedLock sl (lock_);
        return std::move (pending_);
    }

private:
    juce::CriticalSection lock_;
    std::vector<ClipEditCommit> pending_;
};

} // namespace reaperlooper
