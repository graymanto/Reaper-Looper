#pragma once

#include <JuceHeader.h>
#include "../Theme.h"
#include "../../core/model/MidiNote.h"
#include <functional>
#include <vector>

namespace reaperlooper
{

/**
 * The built-in half of Phase 5's dual-mode cell editing (see
 * ReaperCellSync for the REAPER-native half). A focused, from-scratch
 * piano roll - not a port of `sequenced`'s seven-file piano roll system
 * (NoteCanvas/PianoRollEditor/PianoRollGrid/KeyboardStrip/VelocityLane/
 * PointerInteractionController/TouchInteractionController). That one
 * supports touch, a multi-tool system, and a separate velocity lane; this
 * one supports exactly what drawing/editing a clip by hand needs: a piano
 * key sidebar, click-drag to draw a note, drag a note's body to move it
 * or its right edge to resize it, right-click to delete, and a length
 * field for the clip itself.
 *
 * Operates entirely on an owned local copy of the notes (see the ctor) -
 * it never touches Session/Track directly. The caller supplies that copy
 * once, up front, and receives the finished result via Callbacks::onCommit
 * when the user clicks "Save & Close". See ClipEditCommitQueue's doc
 * comment for why this hand-off exists rather than editing Session live:
 * a long-lived editing session is exactly the case where briefly reading
 * a Session pointer (as GridView's per-frame refresh does) would instead
 * become a real, non-benign dangling-pointer risk if the cell were
 * deleted elsewhere while this editor was still open.
 */
class PianoRollEditor final : public juce::Component
{
public:
    struct Callbacks
    {
        std::function<void (std::vector<MidiNote> notes, double lengthBeats)> onCommit;
    };

    PianoRollEditor (std::vector<MidiNote> initialNotes, double initialLengthBeats,
                      juce::Colour trackColour, double beatsPerBar, Callbacks cbs);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    juce::Rectangle<float> gridBounds() const;
    float xForBeat (double beat) const;
    double beatForX (float x) const;
    int pitchForY (float y) const;
    float yForPitch (int pitch) const;
    static double snapBeat (double beat);

    /** Index into notes_ at `pos`, preferring a resize-handle hit if both overlap. -1 if none. */
    int findNoteAt (juce::Point<float> pos, bool& onResizeHandle) const;
    juce::Rectangle<float> noteBounds (const MidiNote&) const;

    void applyLengthEditorText();

    std::vector<MidiNote> notes_;
    double lengthBeats_;
    juce::Colour trackColour_;
    double beatsPerBar_;
    Callbacks cbs_;

    int selectedNote_ { -1 };

    enum class DragMode { None, Drawing, Moving, Resizing };
    DragMode dragMode_ { DragMode::None };
    int dragNoteIndex_ { -1 };
    MidiNote dragOriginalNote_;
    double dragStartBeat_ { 0.0 };
    int dragStartPitch_ { 0 };

    juce::TextButton doneButton_ { "Save & Close" };
    juce::TextButton clearButton_ { "Clear All" };
    juce::Label lengthCaption_;
    juce::TextEditor lengthEditor_;
    juce::Label hintLabel_;

    static constexpr int kLowPitch = 36;  // C2
    static constexpr int kHighPitch = 84; // C6
    static constexpr float kKeyboardWidth = 46.0f;
    static constexpr float kToolbarHeight = 40.0f;
    static constexpr double kSnapBeats = 0.25; // a sixteenth note, at the "beat = quarter note" convention used throughout this project

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PianoRollEditor)
};

} // namespace reaperlooper
