#include "PianoRollEditor.h"
#include <cmath>

namespace reaperlooper
{

namespace
{
    bool isBlackKeyPitch (int pitch)
    {
        static const bool blacks[12] = { false, true, false, true, false, false, true, false, true, false, true, false };
        return blacks[static_cast<size_t> (((pitch % 12) + 12) % 12)];
    }
}

PianoRollEditor::PianoRollEditor (std::vector<MidiNote> initialNotes, double initialLengthBeats,
                                   juce::Colour trackColour, double beatsPerBar, Callbacks cbs)
    : notes_ (std::move (initialNotes)),
      lengthBeats_ (juce::jmax (0.25, initialLengthBeats)),
      trackColour_ (trackColour),
      beatsPerBar_ (beatsPerBar > 0.0 ? beatsPerBar : 4.0),
      cbs_ (std::move (cbs))
{
    doneButton_.onClick = [this]
    {
        applyLengthEditorText();
        if (cbs_.onCommit)
            cbs_.onCommit (notes_, lengthBeats_);
        if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
            dw->exitModalState (0);
    };
    addAndMakeVisible (doneButton_);

    clearButton_.onClick = [this] { notes_.clear(); selectedNote_ = -1; repaint(); };
    addAndMakeVisible (clearButton_);

    lengthCaption_.setText ("Length (beats):", juce::dontSendNotification);
    lengthCaption_.setFont (Theme::uiFont (12.0f));
    lengthCaption_.setColour (juce::Label::textColourId, Theme::textSecondary);
    lengthCaption_.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (lengthCaption_);

    lengthEditor_.setText (juce::String (lengthBeats_), juce::dontSendNotification);
    lengthEditor_.setInputRestrictions (8, "0123456789.");
    lengthEditor_.onReturnKey = [this] { applyLengthEditorText(); };
    lengthEditor_.onFocusLost = [this] { applyLengthEditorText(); };
    addAndMakeVisible (lengthEditor_);

    hintLabel_.setText ("Click-drag to draw \xe2\x80\xa2 drag the right edge to resize \xe2\x80\xa2 right-click to delete",
                        juce::dontSendNotification);
    hintLabel_.setFont (Theme::uiFont (11.0f));
    hintLabel_.setColour (juce::Label::textColourId, Theme::textDim);
    addAndMakeVisible (hintLabel_);

    setSize (900, 700);
}

juce::Rectangle<float> PianoRollEditor::gridBounds() const
{
    auto b = getLocalBounds().toFloat();
    b.removeFromTop (kToolbarHeight);
    b.removeFromLeft (kKeyboardWidth);
    return b;
}

float PianoRollEditor::xForBeat (double beat) const
{
    const auto grid = gridBounds();
    return grid.getX() + static_cast<float> (beat / juce::jmax (0.25, lengthBeats_)) * grid.getWidth();
}

double PianoRollEditor::beatForX (float x) const
{
    const auto grid = gridBounds();
    if (grid.getWidth() <= 0.0f)
        return 0.0;
    return (static_cast<double> (x - grid.getX()) / grid.getWidth()) * lengthBeats_;
}

float PianoRollEditor::yForPitch (int pitch) const
{
    const auto grid = gridBounds();
    const int numPitches = kHighPitch - kLowPitch + 1;
    const float rowHeight = grid.getHeight() / static_cast<float> (numPitches);
    const int rowIndex = kHighPitch - pitch;
    return grid.getY() + static_cast<float> (rowIndex) * rowHeight;
}

int PianoRollEditor::pitchForY (float y) const
{
    const auto grid = gridBounds();
    const int numPitches = kHighPitch - kLowPitch + 1;
    const float rowHeight = grid.getHeight() / static_cast<float> (numPitches);
    if (rowHeight <= 0.0f)
        return kLowPitch;
    const int rowIndex = static_cast<int> ((y - grid.getY()) / rowHeight);
    return juce::jlimit (kLowPitch, kHighPitch, kHighPitch - rowIndex);
}

double PianoRollEditor::snapBeat (double beat)
{
    return juce::jmax (0.0, std::round (beat / kSnapBeats) * kSnapBeats);
}

juce::Rectangle<float> PianoRollEditor::noteBounds (const MidiNote& n) const
{
    const float x1 = xForBeat (n.startBeat);
    const float x2 = xForBeat (n.endBeat());
    const float y = yForPitch (n.pitch);
    const auto grid = gridBounds();
    const float rowHeight = grid.getHeight() / static_cast<float> (kHighPitch - kLowPitch + 1);
    return { x1, y, juce::jmax (2.0f, x2 - x1), rowHeight };
}

int PianoRollEditor::findNoteAt (juce::Point<float> pos, bool& onResizeHandle) const
{
    constexpr float kHandleWidth = 6.0f;
    for (int i = static_cast<int> (notes_.size()) - 1; i >= 0; --i)
    {
        const auto b = noteBounds (notes_[static_cast<size_t> (i)]);
        if (b.contains (pos))
        {
            onResizeHandle = pos.x >= b.getRight() - kHandleWidth;
            return i;
        }
    }
    onResizeHandle = false;
    return -1;
}

void PianoRollEditor::applyLengthEditorText()
{
    const double parsed = lengthEditor_.getText().getDoubleValue();
    if (parsed > 0.0)
        lengthBeats_ = parsed;
}

void PianoRollEditor::paint (juce::Graphics& g)
{
    g.fillAll (Theme::background);

    const auto grid = gridBounds();
    const int numPitches = kHighPitch - kLowPitch + 1;
    const float rowHeight = grid.getHeight() / static_cast<float> (numPitches);

    for (int pitch = kLowPitch; pitch <= kHighPitch; ++pitch)
    {
        const float y = yForPitch (pitch);
        const bool black = isBlackKeyPitch (pitch);

        g.setColour (black ? Theme::backgroundDeep : Theme::surface.withAlpha (0.4f));
        g.fillRect (juce::Rectangle<float> (grid.getX(), y, grid.getWidth(), rowHeight));

        g.setColour (black ? Theme::elevated : Theme::textPrimary.withAlpha (0.9f));
        g.fillRect (juce::Rectangle<float> (0.0f, y, kKeyboardWidth, rowHeight).reduced (0.5f));

        if (pitch % 12 == 0)
        {
            g.setColour (Theme::textDim);
            g.setFont (Theme::monoFont (9.0f));
            g.drawText ("C" + juce::String (pitch / 12 - 1), juce::Rectangle<float> (2.0f, y, kKeyboardWidth - 4.0f, rowHeight),
                        juce::Justification::centredLeft);
        }
    }

    g.setColour (Theme::cellBorder.withAlpha (0.4f));
    for (int pitch = kLowPitch; pitch <= kHighPitch + 1; ++pitch)
    {
        const float y = grid.getY() + static_cast<float> (kHighPitch + 1 - pitch) * rowHeight;
        g.drawHorizontalLine (static_cast<int> (y), grid.getX(), grid.getRight());
    }

    for (double beat = 0.0; beat <= lengthBeats_ + 1.0e-6; beat += 1.0)
    {
        const float x = xForBeat (beat);
        const bool barLine = std::fmod (beat, beatsPerBar_) < 1.0e-6;
        g.setColour (barLine ? Theme::borderHi.withAlpha (0.7f) : Theme::cellBorder.withAlpha (0.3f));
        g.drawVerticalLine (static_cast<int> (x), grid.getY(), grid.getBottom());
    }

    for (int i = 0; i < static_cast<int> (notes_.size()); ++i)
    {
        const auto bounds = noteBounds (notes_[static_cast<size_t> (i)]).reduced (1.0f);
        const bool selected = (i == selectedNote_);
        g.setColour (selected ? trackColour_ : trackColour_.withAlpha (0.80f));
        g.fillRoundedRectangle (bounds, 3.0f);
        g.setColour (selected ? juce::Colours::white : trackColour_.brighter (0.3f));
        g.drawRoundedRectangle (bounds, 3.0f, selected ? 2.0f : 1.0f);
    }

    g.setColour (Theme::borderHi);
    g.drawRect (grid, 1.0f);
}

void PianoRollEditor::resized()
{
    auto bounds = getLocalBounds();
    auto toolbar = bounds.removeFromTop (static_cast<int> (kToolbarHeight));
    doneButton_.setBounds (toolbar.removeFromRight (130).reduced (4));
    clearButton_.setBounds (toolbar.removeFromRight (100).reduced (4));
    lengthEditor_.setBounds (toolbar.removeFromRight (60).reduced (4));
    lengthCaption_.setBounds (toolbar.removeFromRight (110).reduced (4));
    hintLabel_.setBounds (toolbar.reduced (4));
}

void PianoRollEditor::mouseDown (const juce::MouseEvent& e)
{
    const auto pos = e.position;
    if (! gridBounds().contains (pos))
        return;

    bool onHandle = false;
    const int hit = findNoteAt (pos, onHandle);

    if (e.mods.isRightButtonDown())
    {
        if (hit >= 0)
        {
            notes_.erase (notes_.begin() + hit);
            selectedNote_ = -1;
            repaint();
        }
        return;
    }

    if (hit >= 0)
    {
        selectedNote_ = hit;
        dragNoteIndex_ = hit;
        dragOriginalNote_ = notes_[static_cast<size_t> (hit)];
        dragMode_ = onHandle ? DragMode::Resizing : DragMode::Moving;
        dragStartBeat_ = snapBeat (beatForX (pos.x));
        dragStartPitch_ = pitchForY (pos.y);
    }
    else
    {
        MidiNote n;
        n.startBeat = snapBeat (beatForX (pos.x));
        n.lengthBeats = kSnapBeats;
        n.pitch = pitchForY (pos.y);
        n.velocity = 100;
        n.channel = 1;
        notes_.push_back (n);

        selectedNote_ = static_cast<int> (notes_.size()) - 1;
        dragNoteIndex_ = selectedNote_;
        dragOriginalNote_ = n;
        dragMode_ = DragMode::Drawing;
        dragStartBeat_ = n.startBeat;
        dragStartPitch_ = n.pitch;
    }

    repaint();
}

void PianoRollEditor::mouseDrag (const juce::MouseEvent& e)
{
    if (dragMode_ == DragMode::None || dragNoteIndex_ < 0 || dragNoteIndex_ >= static_cast<int> (notes_.size()))
        return;

    auto& note = notes_[static_cast<size_t> (dragNoteIndex_)];
    const auto pos = e.position;
    const double beat = snapBeat (beatForX (pos.x));

    switch (dragMode_)
    {
        case DragMode::Drawing:
        case DragMode::Resizing:
        {
            const double newEnd = juce::jmax (beat, dragOriginalNote_.startBeat + kSnapBeats);
            note.startBeat = dragOriginalNote_.startBeat;
            note.lengthBeats = juce::jmax (kSnapBeats, newEnd - note.startBeat);
            break;
        }
        case DragMode::Moving:
        {
            const double deltaBeat = beat - dragStartBeat_;
            const int pitch = pitchForY (pos.y);
            const int deltaPitch = pitch - dragStartPitch_;
            note.startBeat = juce::jmax (0.0, dragOriginalNote_.startBeat + deltaBeat);
            note.pitch = juce::jlimit (kLowPitch, kHighPitch, dragOriginalNote_.pitch + deltaPitch);
            break;
        }
        case DragMode::None:
            break;
    }

    repaint();
}

void PianoRollEditor::mouseUp (const juce::MouseEvent&)
{
    dragMode_ = DragMode::None;
    dragNoteIndex_ = -1;
}

} // namespace reaperlooper
