#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "ui/ReaperLooperLookAndFeel.h"
#include "ui/transport/TransportBar.h"
#include "ui/grid/GridView.h"
#include "core/model/MidiNote.h"
#include <vector>

namespace reaperlooper
{

/**
 * The grid editor. TransportBar + GridView (Phase 4), plus Phase 5's
 * dual-mode cell editing: double-clicking an occupied cell opens either
 * the built-in PianoRollEditor or hands off to REAPER's own MIDI editor,
 * depending on the TransportBar's "Built-in editor"/"Edit in REAPER"
 * setting (held by the processor, saved with the project).
 *
 * Every Session-mutating interaction is pushed into the processor's
 * UiEventQueue or ClipEditCommitQueue (never applied directly here - see
 * their doc comments for why); routing calls TrackRouter directly since
 * that only talks to REAPER, not Session. refresh() (the timer callback)
 * only reads.
 */
class ReaperLooperEditor final : public juce::AudioProcessorEditor,
                                  private juce::Timer
{
public:
    explicit ReaperLooperEditor (ReaperLooperProcessor&);
    ~ReaperLooperEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    juce::String buildReaperStatusText() const;
    juce::String buildHardwareStatusText() const;

    /** A momentary, by-value read of (track,row)'s current notes/length - never a retained pointer. See PianoRollEditor's doc comment for why that distinction matters here specifically. */
    std::pair<std::vector<MidiNote>, double> fetchNotesAndLength (int track, int row) const;
    juce::Colour colourForTrack (int track) const;

    void openPianoRollFor (int track, int row);
    void openInReaper (int track, int row);
    void syncFromReaper (int track, int row);
    void editCell (int track, int row);
    void createBlankAndEdit (int track, int row);
    void chooseFileFor (int track, int row);
    void importFile (int track, int row, const juce::File& file);
    void importMidiFile (int track, int row, const juce::File& file);
    void importAudioFile (int track, int row, const juce::File& file);
    void openAudioClipSettings (int track, int row);
    double currentBarLength() const;

    ReaperLooperProcessor& processor_;
    ReaperLooperLookAndFeel lookAndFeel_;

    TransportBar transportBar_;
    GridView gridView_;
    std::unique_ptr<juce::FileChooser> fileChooser_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReaperLooperEditor)
};

} // namespace reaperlooper
