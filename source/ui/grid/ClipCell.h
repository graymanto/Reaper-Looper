#pragma once

#include <JuceHeader.h>
#include "../Theme.h"
#include <functional>

namespace reaperlooper
{

/**
 * A single grid cell. Visually ported from `sequenced`'s ClipCell - the
 * circular badge, double-ring glow, and track-colour tinting are its
 * actual visual identity and are unchanged - but with a much smaller
 * interaction surface, scoped to what this phase actually needs:
 *
 *  - no variations, library, or copy/paste (features this project
 *    hasn't built)
 *  - no density-weighted radial spikes (Clip has no note-density query
 *    yet) - a plain evenly-spaced tick ring instead
 *  - double-click an empty cell creates a blank clip and opens it for
 *    editing; right-click opens a menu (new / import file / edit /
 *    delete); dropping a .mid or audio file on a cell imports it there.
 *
 * ClipCell never touches Session/Track directly (matching `sequenced`'s
 * design) - GridView pushes a plain State snapshot in via setState() each
 * refresh, and reports interactions back through Callbacks.
 */
class ClipCell final : public juce::Component,
                       public juce::FileDragAndDropTarget
{
public:
    struct Callbacks
    {
        std::function<void (int track, int row)> onTrigger;           ///< Left-click a clip.
        std::function<void (int track, int row)> onTriggerImmediate;  ///< Shift+click: bypass quantize.
        std::function<void (int track, int row)> onRelease;           ///< Mouse-up over a clip (Gate mode release).
        std::function<void (int track, int row)> onCreateBlank;       ///< Double-click an empty cell, or "New blank clip" in its menu.
        std::function<void (int track, int row)> onImportFile;        ///< "Import file..." in the menu - the owner shows the file chooser.
        std::function<void (int track, int row, juce::String path)> onFileDropped; ///< A .mid or audio file dropped on the cell.
        std::function<void (int track, int row)> onDelete;            ///< "Delete" in an occupied cell's menu.
        std::function<void (int track, int row)> onEdit;              ///< Double-click an occupied cell.
        std::function<void (int track, int row)> onEditAlternate;     ///< Shift+double-click an occupied cell - meaning depends on the active cell-editing mode (GridView's owner decides).
    };

    struct State
    {
        bool hasClip { false };
        bool isAudio { false };
        bool isActive { false };
        bool isQueued { false };
        bool isStopQueued { false };
        double lengthBeats { 0.0 };
    };

    ClipCell (int logicalTrack, int logicalRow, Callbacks cbs);

    void setTrackIndex (int t) noexcept { track_ = t; }
    void setRowIndex (int r) noexcept { row_ = r; }

    /** `progressFraction` is 0-1, only meaningful when state.isActive. */
    void setState (const State& s, juce::Colour trackColour, double beatsPerBar, double progressFraction);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray& files, int, int) override;

private:
    void showContextMenu();

    void drawTickRing (juce::Graphics&, float cx, float cy, float radius) const;
    void drawProgressSweep (juce::Graphics&, float cx, float cy, float radius) const;
    void drawClipTypeIcon (juce::Graphics&, float cx, float cy, float size) const;

    int track_;
    int row_;
    Callbacks cbs_;
    State state_;
    juce::Colour trackColour_ { Theme::accent };
    double beatsPerBar_ { 4.0 };
    double progressFraction_ { 0.0 };
    bool hovered_ { false };
    bool pressed_ { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ClipCell)
};

} // namespace reaperlooper
