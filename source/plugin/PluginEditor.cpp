#include "PluginEditor.h"
#include "reaper/TrackRegistry.h"
#include "reaper/TrackRouter.h"
#include "reaper/TransportBridge.h"
#include "core/model/MidiClip.h"
#include "core/engine/MidiOutputMerger.h"
#include "core/model/MidiFileImport.h"
#include "core/model/AudioClip.h"
#include "core/model/AudioTempoGuess.h"
#include "AudioFileLoader.h"
#include "ui/pianoroll/PianoRollEditor.h"

namespace reaperlooper
{

namespace
{
    constexpr int kTimerHz = 15; // matches sequenced's "fast while there's anything to animate" rate; cheap enough to just always run it.
    constexpr int kTransportBarHeight = 40;
}

ReaperLooperEditor::ReaperLooperEditor (ReaperLooperProcessor& p)
    : juce::AudioProcessorEditor (&p), processor_ (p),
      transportBar_ ({
          [this] { TransportBridge::toggleRecord (processor_.getReaperApi().getFunctions()); },
          // Applies to new tracks only, not retroactively to existing ones -
          // matches Session::setGlobalDefaultQuantize()'s own documented
          // scope. Queued rather than called directly for the same reason
          // every other Session mutation is - see UiEventQueue's doc comment.
          [this] (LaunchQuantize q) { processor_.getUiEventQueue().pushSetGlobalQuantize (q); },
          [this] (CellEditorMode m) { processor_.setCellEditorMode (m); },
          [this] (bool armed) { processor_.setPerformanceArmed (armed); }
      }),
      gridView_ ({
          [this] (int t, int r) { processor_.getUiEventQueue().pushPadDown (t, r); },
          [this] (int t, int r) { processor_.getUiEventQueue().pushPadDownImmediate (t, r); },
          [this] (int t, int r) { processor_.getUiEventQueue().pushPadUp (t, r); },
          [this] (int t, int r) { createBlankAndEdit (t, r); },
          [this] (int t, int r) { chooseFileFor (t, r); },
          [this] (int t, int r, juce::String path) { importFile (t, r, juce::File (path)); },
          [this] (int t, int r) { processor_.getUiEventQueue().pushClearClip (t, r); },
          [this] (int t, int r) { editCell (t, r); },
          [this] (int t, int r) { if (processor_.getCellEditorMode() == CellEditorMode::ReaperNative) syncFromReaper (t, r); },
          [this] (int r) { processor_.getUiEventQueue().pushSceneLaunch (r); },
          [this] (int t) { processor_.getUiEventQueue().pushTrackStop (t); },
          [this] { processor_.getUiEventQueue().pushAddTrack(); },
          [this] { processor_.getUiEventQueue().pushAddScene(); },
          [this] (int t, MediaTrack* oldDest, MediaTrack* newDest)
          {
              const auto& api = processor_.getReaperApi();
              auto* hostTrack = api.getHostTrack();
              if (hostTrack == nullptr)
                  return;
              auto* proj = api.getHostProject();
              const auto& f = api.getFunctions();

              // Known Phase 4 limitation: if two columns are routed to the
              // SAME destination track, they share one REAPER send
              // (TrackRouter matches sends by destination track only, not
              // by channel) - the most recently set channel wins for that
              // shared send. Narrow enough to accept for now; see the README.
              if (oldDest != nullptr && oldDest != newDest)
                  TrackRouter::unroute (f, proj, hostTrack, oldDest);
              if (newDest != nullptr)
                  TrackRouter::routeColumnToTrack (f, proj, hostTrack, newDest, MidiOutputMerger::channelForColumn (t));
              processor_.refreshRoutedColumns(); // move the column's audio off the main mix right away
          },
          [this] (int delta) { processor_.getUiEventQueue().pushPageTracks (delta); },
          [this] (int delta) { processor_.getUiEventQueue().pushPageRows (delta); }
      })
{
    setLookAndFeel (&lookAndFeel_);
    transportBar_.showSettings (processor_.getSession().getGlobalDefaultQuantize(), processor_.getCellEditorMode());

    addAndMakeVisible (transportBar_);
    addAndMakeVisible (gridView_);

    setResizable (true, true);
    setResizeLimits (720, 480, 2400, 1600);
    setSize (1100, 760);

    startTimerHz (kTimerHz);
    timerCallback(); // paint something sensible before the first tick
}

ReaperLooperEditor::~ReaperLooperEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void ReaperLooperEditor::paint (juce::Graphics& g)
{
    g.fillAll (Theme::backgroundDeep);
}

void ReaperLooperEditor::resized()
{
    auto bounds = getLocalBounds();
    transportBar_.setBounds (bounds.removeFromTop (kTransportBarHeight));
    gridView_.setBounds (bounds.reduced (6));
}

void ReaperLooperEditor::timerCallback()
{
    const auto& api = processor_.getReaperApi();
    const auto transport = processor_.getLastTransportState();

    transportBar_.showPerformanceState (processor_.isPerformanceArmed(), processor_.isCapturingPerformance(),
                                        processor_.getLastPerformanceResult());
    transportBar_.refresh (transport, buildReaperStatusText(), buildHardwareStatusText());

    // LED feedback for the hardware controller - message thread, matching
    // LaunchpadController's documented thread-safety contract (processBlock
    // on the audio thread only updates Session state).
    processor_.getLaunchpadController().sendLedUpdates (processor_.getSession(), processor_.getViewport());

    std::vector<TrackRegistry::TrackInfo> reaperTracks;
    std::vector<MediaTrack*> columnDestinations (static_cast<size_t> (processor_.getSession().getNumTracks()), nullptr);
    if (api.isConnected())
    {
        reaperTracks = TrackRegistry::listTracks (api.getFunctions(), api.getHostProject());
        // Routing lives in REAPER's sends, so read it back from there:
        // correct after a reload, after paging, and after edits made in
        // REAPER's own routing window.
        for (size_t i = 0; i < columnDestinations.size(); ++i)
            columnDestinations[i] = TrackRouter::destinationForChannel (api.getFunctions(), api.getHostTrack(),
                                                                       MidiOutputMerger::channelForColumn (static_cast<int> (i)));
    }

    gridView_.refresh (processor_.getSession(), processor_.getViewport(), transport.barLengthQuarterNotes,
                       reaperTracks, api.getHostTrack(), transport.positionQuarterNotes, columnDestinations);
}

juce::String ReaperLooperEditor::buildReaperStatusText() const
{
    const auto& api = processor_.getReaperApi();
    if (api.isConnected())
        return "REAPER: connected";
    if (api.numUnresolvedFunctions() > 0)
        return "REAPER: partial (" + juce::String (api.numUnresolvedFunctions()) + " unresolved)";
    return "REAPER: not connected";
}

std::pair<std::vector<MidiNote>, double> ReaperLooperEditor::fetchNotesAndLength (int track, int row) const
{
    // A momentary, by-value read, never a retained pointer - see the
    // class doc comment and PianoRollEditor's for why that distinction
    // is the actual safety boundary here, not just a style preference.
    const auto& session = processor_.getSession();
    if (track < 0 || track >= session.getNumTracks())
        return { {}, currentBarLength() };

    // Empty cell (e.g. a blank clip whose creation the audio thread hasn't
    // applied yet): edit an empty one-bar clip.
    const auto* clip = session.getTrack (track).getClip (row);
    if (clip == nullptr)
        return { {}, currentBarLength() };

    if (const auto* midiClip = dynamic_cast<const MidiClip*> (clip))
        return { midiClip->getNotes(), midiClip->getLengthBeats() };

    return { {}, clip->getLengthBeats() };
}

juce::Colour ReaperLooperEditor::colourForTrack (int track) const
{
    const auto& session = processor_.getSession();
    if (track < 0 || track >= session.getNumTracks())
        return Theme::textDim;

    const auto argb = session.getTrack (track).getColourARGB();
    return argb != 0 ? juce::Colour (argb) : Theme::trackColours[static_cast<size_t> (track % 8)];
}

void ReaperLooperEditor::openPianoRollFor (int track, int row)
{
    auto [notes, lengthBeats] = fetchNotesAndLength (track, row);
    const auto colour = colourForTrack (track);
    const auto beatsPerBar = processor_.getLastTransportState().barLengthQuarterNotes;

    PianoRollEditor::Callbacks cbs;
    cbs.onCommit = [this, track, row] (std::vector<MidiNote> newNotes, double newLength)
    {
        ClipEditCommit commit;
        commit.track = track;
        commit.row = row;
        commit.notes = std::move (newNotes);
        commit.lengthBeats = newLength;
        processor_.getClipEditCommitQueue().push (std::move (commit));
    };

    auto* content = new PianoRollEditor (std::move (notes), lengthBeats, colour, beatsPerBar, cbs);

    juce::DialogWindow::LaunchOptions opts;
    opts.content.setOwned (content);
    opts.dialogTitle = "Edit Clip";
    opts.dialogBackgroundColour = Theme::background;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = true;
    opts.launchAsync();
}

void ReaperLooperEditor::openInReaper (int track, int row)
{
    const auto& api = processor_.getReaperApi();
    if (! api.isConnected())
        return;

    const auto [notes, lengthBeats] = fetchNotesAndLength (track, row);
    auto& sync = processor_.getReaperCellSync();
    sync.relinkOnce (api.getFunctions(), api.getHostProject());
    sync.syncNotesToItem (api.getFunctions(), api.getHostProject(), track, row, notes, lengthBeats);
    sync.openNativeEditor (api.getFunctions(), api.getHostProject(), track, row);
}

void ReaperLooperEditor::syncFromReaper (int track, int row)
{
    const auto& api = processor_.getReaperApi();
    if (! api.isConnected())
        return;

    auto& sync = processor_.getReaperCellSync();
    sync.relinkOnce (api.getFunctions(), api.getHostProject());
    if (! sync.hasItem (api.getFunctions(), api.getHostProject(), track, row))
        return;

    auto notes = sync.readNotesFromItem (api.getFunctions(), api.getHostProject(), track, row);
    const auto [existingNotes, lengthBeats] = fetchNotesAndLength (track, row);
    juce::ignoreUnused (existingNotes);

    ClipEditCommit commit;
    commit.track = track;
    commit.row = row;
    commit.notes = std::move (notes);
    commit.lengthBeats = lengthBeats;
    processor_.getClipEditCommitQueue().push (std::move (commit));
}

double ReaperLooperEditor::currentBarLength() const
{
    const double bar = processor_.getLastTransportState().barLengthQuarterNotes;
    return bar > 0.0 ? bar : 4.0;
}

void ReaperLooperEditor::editCell (int track, int row)
{
    const auto& session = processor_.getSession();
    if (track >= 0 && track < session.getNumTracks()
        && dynamic_cast<const AudioClip*> (session.getTrack (track).getClip (row)) != nullptr)
    {
        openAudioClipSettings (track, row); // no note editor for audio
        return;
    }

    if (processor_.getCellEditorMode() == CellEditorMode::BuiltIn)
        openPianoRollFor (track, row);
    else
        openInReaper (track, row);
}

void ReaperLooperEditor::createBlankAndEdit (int track, int row)
{
    processor_.getUiEventQueue().pushCreateBlank (track, row);
    editCell (track, row);
}

void ReaperLooperEditor::chooseFileFor (int track, int row)
{
    fileChooser_ = std::make_unique<juce::FileChooser> ("Import MIDI or audio file",
                                                        juce::File::getSpecialLocation (juce::File::userHomeDirectory),
                                                        "*.mid;*.midi;*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
    fileChooser_->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                               [safeThis = juce::Component::SafePointer<ReaperLooperEditor> (this), track, row] (const juce::FileChooser& fc)
                               {
                                   if (safeThis == nullptr)
                                       return;
                                   const auto file = fc.getResult();
                                   if (file.existsAsFile())
                                       safeThis->importFile (track, row, file);
                               });
}

void ReaperLooperEditor::importFile (int track, int row, const juce::File& file)
{
    if (AudioClip::isSupportedFileName (file.getFullPathName()))
        importAudioFile (track, row, file);
    else
        importMidiFile (track, row, file);
}

void ReaperLooperEditor::importAudioFile (int track, int row, const juce::File& file)
{
    juce::String error;
    auto loaded = AudioFileLoader::load (file, processor_.getSampleRate(), &error);
    if (! loaded.has_value())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't import audio file",
                                                file.getFileName() + ": " + error);
        return;
    }

    const auto transport = processor_.getLastTransportState();
    const auto tempo = AudioTempoGuess::guess (loaded->durationSeconds, loaded->metadataBpm, file.getFileName(),
                                               transport.bpm, currentBarLength());

    auto clip = std::make_unique<AudioClip>();
    clip->setFilePath (file.getFullPathName());
    clip->setName (file.getFileNameWithoutExtension());
    clip->setOriginalBpm (tempo.originalBpm);
    clip->setLengthBeats (tempo.lengthBeats);
    clip->setSample (std::move (loaded->sample));

    ClipEditCommit commit;
    commit.track = track;
    commit.row = row;
    commit.newClip = std::move (clip);
    processor_.getClipEditCommitQueue().push (std::move (commit));
}

void ReaperLooperEditor::openAudioClipSettings (int track, int row)
{
    const auto* clip = dynamic_cast<const AudioClip*> (processor_.getSession().getTrack (track).getClip (row));
    if (clip == nullptr)
        return;

    auto* w = new juce::AlertWindow ("Audio clip: " + clip->getName(),
                                     "The tempo the file was made at, and how many beats it loops over.",
                                     juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("bpm", juce::String (clip->getOriginalBpm(), 2), "Original tempo (BPM)");
    w->addTextEditor ("beats", juce::String (clip->getLengthBeats(), 2), "Loop length (beats)");
    w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    w->enterModalState (true, juce::ModalCallbackFunction::create (
        [this, w, track, row, safeThis = juce::Component::SafePointer<ReaperLooperEditor> (this)] (int result)
        {
            if (result != 1 || safeThis == nullptr)
                return;
            const double bpm = w->getTextEditorContents ("bpm").getDoubleValue();
            const double beats = w->getTextEditorContents ("beats").getDoubleValue();
            if (bpm <= 0.0 || beats <= 0.0)
                return;

            ClipEditCommit commit;
            commit.track = track;
            commit.row = row;
            commit.audioTempoAndLength = std::make_pair (bpm, beats);
            processor_.getClipEditCommitQueue().push (std::move (commit));
        }), true);
}

void ReaperLooperEditor::importMidiFile (int track, int row, const juce::File& file)
{
    auto result = MidiFileImport::fromFile (file, currentBarLength());
    if (! result.has_value())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't import MIDI file",
                                                file.getFileName() + " isn't a readable, beat-timed MIDI file.");
        return;
    }

    // Keep a REAPER-native cell's shadow item in step, so a later "pull
    // edits from REAPER" doesn't bring back the pre-import notes.
    const auto& api = processor_.getReaperApi();
    if (api.isConnected())
    {
        auto& sync = processor_.getReaperCellSync();
        sync.relinkOnce (api.getFunctions(), api.getHostProject());
        if (sync.hasItem (api.getFunctions(), api.getHostProject(), track, row))
            sync.syncNotesToItem (api.getFunctions(), api.getHostProject(), track, row, result->notes, result->lengthBeats);
    }

    ClipEditCommit commit;
    commit.track = track;
    commit.row = row;
    commit.notes = std::move (result->notes);
    commit.lengthBeats = result->lengthBeats;
    commit.name = file.getFileNameWithoutExtension();
    processor_.getClipEditCommitQueue().push (std::move (commit));
}

juce::String ReaperLooperEditor::buildHardwareStatusText() const
{
    const auto& controller = processor_.getLaunchpadController();
    if (controller.getDeviceType() == LaunchpadDeviceType::None)
        return "Controller: none";
    if (controller.getInputDeviceId().isEmpty() && controller.getOutputDeviceId().isEmpty())
        return "APC mini mk2: not found";
    return controller.isOutputConnected() ? "APC mini mk2: connected" : "APC mini mk2: input only";
}

} // namespace reaperlooper
