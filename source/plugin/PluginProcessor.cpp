#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "reaper/TransportBridge.h"
#include "core/model/MidiClip.h"
#include "core/engine/MidiOutputMerger.h"
#include "core/session/PluginState.h"
#include "reaper/PerformanceWriter.h"
#include "reaper/ReaperStretcher.h"
#include "reaper/TrackRouter.h"
#include "core/model/AudioClip.h"
#include "AudioFileLoader.h"

namespace reaperlooper
{

juce::AudioProcessor::BusesProperties ReaperLooperProcessor::makeBuses()
{
    auto props = BusesProperties().withOutput ("Main", juce::AudioChannelSet::stereo(), true);
    for (int i = 1; i <= kNumAudioColumns; ++i)
        props = props.withOutput ("Column " + juce::String (i), juce::AudioChannelSet::stereo(), true);
    return props;
}

ReaperLooperProcessor::ReaperLooperProcessor()
    : AudioProcessor (makeBuses())
{
    for (size_t i = 0; i < columnAudioPtrs_.size(); ++i)
        columnAudioPtrs_[i] = &columnAudioViews_[i];

    // A reasonable starting grid, matching the APC mini mk2's 8x8 physical
    // surface - fully growable from here via the UI's "+ Track"/"+ Scene".
    for (int i = 0; i < 8; ++i)
        session_.addTrack();
    for (int i = 0; i < 8; ++i)
        session_.addScene();

    finishedTakes_.reserve (8); // so the audio thread's hand-off push doesn't allocate in practice

    launchpadController_.setDeviceType (LaunchpadDeviceType::ApcMiniMk2);
    autoDetectApcMiniMk2();

    startTimerHz (2); // see timerCallback()
}

ReaperLooperProcessor::~ReaperLooperProcessor()
{
    stopTimer();
    cancelPendingUpdate();
}

void ReaperLooperProcessor::autoDetectApcMiniMk2()
{
    const auto nameHint = LaunchpadProfile::forDevice (LaunchpadDeviceType::ApcMiniMk2).deviceNameHint();

    for (const auto& dev : juce::MidiInput::getAvailableDevices())
        if (dev.name.containsIgnoreCase (nameHint))
            { launchpadController_.setInputDeviceId (dev.identifier); break; }

    for (const auto& dev : juce::MidiOutput::getAvailableDevices())
        if (dev.name.containsIgnoreCase (nameHint))
            { launchpadController_.setOutputDeviceId (dev.identifier); break; }
}

void ReaperLooperProcessor::prepareToPlay (double sampleRate, int)
{
    // Audio clips stretch with REAPER's own engine when it's there.
    // Set before prepare(), which also prepares (calibrates) each stretcher.
    if (reaperApi_.isConnected() && ReaperStretcher::create (reaperApi_.getFunctions()) != nullptr)
        session_.setStretcherFactory ([this]() -> std::unique_ptr<AudioStretcher>
        {
            if (auto s = ReaperStretcher::create (reaperApi_.getFunctions()))
                return s;
            return std::make_unique<VarispeedStretcher>();
        });

    session_.prepare (sampleRate);

    // Samples decoded before we knew the rate (setStateInformation usually
    // comes first) are re-decoded at this rate, off this call.
    for (int t = 0; t < session_.getNumTracks(); ++t)
        for (int r = 0; r < session_.getTrack (t).getNumRows(); ++r)
            if (auto* a = dynamic_cast<AudioClip*> (session_.getTrack (t).getClip (r)); a != nullptr && a->hasSample()
                && std::abs (a->getSample()->sampleRate - sampleRate) > 0.5)
            {
                needsSampleReload_.store (true);
                triggerAsyncUpdate();
            }
    launchpadController_.prepare (sampleRate);
}

void ReaperLooperProcessor::releaseResources() {}

bool ReaperLooperProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (! layouts.inputBuses.isEmpty() && ! layouts.getMainInputChannelSet().isDisabled())
        return false;
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    for (const auto& bus : layouts.outputBuses)
        if (! bus.isDisabled() && bus != juce::AudioChannelSet::stereo())
            return false;
    return true;
}

void ReaperLooperProcessor::ensureTrackOutputs()
{
    // Rare (only when the grid grows), so the allocation on the audio
    // thread is acceptable. Must run before anything indexes trackOutputs_
    // by track - including the very first block, when it starts empty.
    if (trackOutputs_.size() < static_cast<size_t> (session_.getNumTracks()))
        trackOutputs_.resize (static_cast<size_t> (session_.getNumTracks()));
}

void ReaperLooperProcessor::dispatchUiEvents (const HostTransportState& transport)
{
    // All of these mutate Session/Track state (or the shared viewport) that
    // processBlock() itself reads/writes with no internal locking by
    // design - applying them here, inline in the audio thread's own call,
    // is what makes that safe. See UiEventQueue's doc comment.
    for (const auto& e : uiEventQueue_.drain())
    {
        ensureTrackOutputs();
        const bool trackInRange = e.track >= 0 && e.track < session_.getNumTracks();
        juce::MidiBuffer* trackOutput = trackInRange ? &trackOutputs_[static_cast<size_t> (e.track)] : nullptr;

        switch (e.type)
        {
            case UiEventQueue::Type::PadDown:
                if (trackOutput != nullptr) session_.getTrack (e.track).handlePadDown (e.row, transport, *trackOutput);
                break;
            case UiEventQueue::Type::PadUp:
                if (trackOutput != nullptr) session_.getTrack (e.track).handlePadUp (e.row, transport, *trackOutput);
                break;
            case UiEventQueue::Type::PadDownImmediate:
                if (trackOutput != nullptr) session_.getTrack (e.track).handlePadDownImmediate (e.row, transport, *trackOutput);
                break;
            case UiEventQueue::Type::SceneLaunch:
                session_.handleSceneLaunch (e.row, transport);
                break;
            case UiEventQueue::Type::TrackStop:
                if (trackInRange) session_.getTrack (e.track).queueStopAll (transport);
                break;
            case UiEventQueue::Type::ClearClip:
                if (trackInRange)
                {
                    session_.getTrack (e.track).flushNotesIfActive (e.row, *trackOutput);
                    session_.getTrack (e.track).clearClip (e.row);
                }
                break;
            case UiEventQueue::Type::CreateBlank:
                if (trackInRange && ! session_.getTrack (e.track).hasClip (e.row))
                {
                    auto clip = std::make_unique<MidiClip>();
                    clip->setLengthBeats (transport.barLengthQuarterNotes > 0.0 ? transport.barLengthQuarterNotes : 4.0);
                    session_.getTrack (e.track).setClip (e.row, std::move (clip));
                }
                break;
            case UiEventQueue::Type::AddTrack:
                session_.addTrack();
                viewport_.clampTo (session_.getNumTracks(), session_.getNumRows());
                break;
            case UiEventQueue::Type::AddScene:
                session_.addScene();
                viewport_.clampTo (session_.getNumTracks(), session_.getNumRows());
                break;
            case UiEventQueue::Type::PageTracks:
                viewport_.originTrack += e.track;
                viewport_.clampTo (session_.getNumTracks(), session_.getNumRows());
                break;
            case UiEventQueue::Type::PageRows:
                viewport_.originRow += e.row;
                viewport_.clampTo (session_.getNumTracks(), session_.getNumRows());
                break;
            case UiEventQueue::Type::SetGlobalQuantize:
                session_.setGlobalDefaultQuantize (static_cast<LaunchQuantize> (e.track));
                break;
        }
    }
}

void ReaperLooperProcessor::dispatchClipEditCommits()
{
    // Same reasoning as dispatchUiEvents() - a commit (from either the
    // built-in PianoRollEditor's "Save & Close" or REAPER-native mode's
    // "sync from REAPER") replaces a Track's clip, so it's applied here,
    // not from wherever the commit was produced (the message thread).
    for (auto& commit : clipEditCommitQueue_.drain())
    {
        if (commit.track < 0 || commit.track >= session_.getNumTracks())
            continue;

        ensureTrackOutputs();
        auto& track = session_.getTrack (commit.track);
        track.flushNotesIfActive (commit.row, trackOutputs_[static_cast<size_t> (commit.track)]);

        if (commit.newClip != nullptr)
        {
            track.setClip (commit.row, std::move (commit.newClip));
            continue;
        }

        if (commit.audioTempoAndLength.has_value())
        {
            if (auto* audioClip = dynamic_cast<AudioClip*> (track.getClip (commit.row)))
            {
                audioClip->setOriginalBpm (commit.audioTempoAndLength->first);
                audioClip->setLengthBeats (commit.audioTempoAndLength->second);
            }
            continue;
        }

        // Edit an existing MIDI clip in place, so its launch mode, follow
        // action, quantize and name survive the edit; only create a new
        // clip for an empty (or non-MIDI) cell.
        auto* midiClip = dynamic_cast<MidiClip*> (track.getClip (commit.row));
        if (midiClip == nullptr)
        {
            track.setClip (commit.row, std::make_unique<MidiClip>());
            midiClip = dynamic_cast<MidiClip*> (track.getClip (commit.row));
        }

        midiClip->setLengthBeats (commit.lengthBeats);
        midiClip->setNotes (std::move (commit.notes));
        if (commit.name.isNotEmpty())
            midiClip->setName (commit.name);
    }
}

void ReaperLooperProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    const int numSamples = buffer.getNumSamples();
    const auto transport = TransportBridge::read (reaperApi_.getFunctions(), reaperApi_.getHostProject());

    {
        const juce::SpinLock::ScopedLockType sl (transportStateLock_);
        lastTransportState_ = transport;
    }

    // The host track's incoming MIDI (e.g. a keyboard armed on this track)
    // feeds Capture's history; it is not passed through - the output is
    // only what the grid plays, so column routing stays exact.
    liveInput_.swapWith (midi);
    midi.clear();

    // Point each column's audio at its own bus if it's routed, or at the
    // main pair otherwise (unrouted columns mix there, so they're audible).
    buffer.clear();
    {
        const auto mask = routedColumnsMask_.load();
        const int mainL = getChannelIndexInProcessBlockBuffer (false, 0, 0);
        float* mainPtrs[2] = { buffer.getWritePointer (mainL), buffer.getWritePointer (mainL + 1) };

        for (int c = 0; c < kNumAudioColumns; ++c)
        {
            float* ptrs[2] = { mainPtrs[0], mainPtrs[1] };
            const int bus = c + 1;
            if (((mask >> c) & 1u) != 0 && bus < getBusCount (false) && getBus (false, bus)->isEnabled())
            {
                const int l = getChannelIndexInProcessBlockBuffer (false, bus, 0);
                if (l + 1 < buffer.getNumChannels())
                {
                    ptrs[0] = buffer.getWritePointer (l);
                    ptrs[1] = buffer.getWritePointer (l + 1);
                }
            }
            columnAudioViews_[static_cast<size_t> (c)].setDataToReferTo (ptrs, 2, numSamples);
        }
    }

    ensureTrackOutputs();
    dispatchUiEvents (transport);
    dispatchClipEditCommits();

    // Pad/scene/track-button input from real hardware -> Session/Track calls.
    launchpadController_.processBlock (session_, viewport_, transport, numSamples, trackOutputs_);

    // Advance playback, then hand every column's MIDI to REAPER on that
    // column's own channel - the channel its TrackRouter send filters on.
    session_.processBlock (trackOutputs_, numSamples, transport, liveInput_,
                           columnAudioPtrs_.data(), kNumAudioColumns);
    updatePerformanceRecording (transport, numSamples);
    MidiOutputMerger::mergeAndClear (trackOutputs_, midi, numSamples);
}

void ReaperLooperProcessor::updatePerformanceRecording (const HostTransportState& transport, int numSamples)
{
    const double sr = getSampleRate();
    const double beatsPerSample = sr > 0.0 ? (transport.bpm / 60.0) / sr : 0.0;
    const double blockStartQn = transport.positionQuarterNotes;
    const bool shouldRecord = performanceArmed_.load() && transport.isPlaying;

    if (performanceRecorder_.isRecording())
    {
        // A loop wrap or seek breaks the take's timeline: finish it there
        // and start a fresh one (so each loop pass becomes its own items).
        const bool jumped = blockStartQn < lastBlockEndQn_ - 0.01 || blockStartQn > lastBlockEndQn_ + 0.5;

        if (! shouldRecord || jumped)
            finishPerformanceTake (lastBlockEndQn_);
    }

    if (shouldRecord && ! performanceRecorder_.isRecording())
        performanceRecorder_.start (blockStartQn);

    performanceRecorder_.captureBlock (session_, trackOutputs_, blockStartQn, beatsPerSample, numSamples);
    capturingPerformance_.store (performanceRecorder_.isRecording());
    lastBlockEndQn_ = blockStartQn + beatsPerSample * numSamples;
}

void ReaperLooperProcessor::finishPerformanceTake (double endQn)
{
    // Caller must own the recorder: the audio thread, or anyone holding
    // the callback lock (see timerCallback()).
    auto take = performanceRecorder_.finish (endQn);
    capturingPerformance_.store (false);
    if (! take.isEmpty())
    {
        const juce::SpinLock::ScopedLockType sl (finishedTakesLock_);
        finishedTakes_.push_back (std::move (take));
    }
    triggerAsyncUpdate();
}

void ReaperLooperProcessor::refreshRoutedColumns()
{
    juce::uint32 mask = 0;
    if (reaperApi_.isConnected())
        for (int c = 0; c < kNumAudioColumns; ++c)
            if (TrackRouter::destinationForChannel (reaperApi_.getFunctions(), reaperApi_.getHostTrack(),
                                                    MidiOutputMerger::channelForColumn (c)) != nullptr)
                mask |= (1u << c);
    routedColumnsMask_.store (mask);
}

void ReaperLooperProcessor::reloadAudioSamples()
{
    struct Pending { int track, row; juce::String path; };
    std::vector<Pending> pending;
    {
        const juce::ScopedLock sl (getCallbackLock());
        for (int t = 0; t < session_.getNumTracks(); ++t)
            for (int r = 0; r < session_.getTrack (t).getNumRows(); ++r)
                if (auto* a = dynamic_cast<AudioClip*> (session_.getTrack (t).getClip (r)); a != nullptr && ! a->hasSample())
                    pending.push_back ({ t, r, a->getFilePath() });
    }

    int missing = 0;
    for (const auto& p : pending)
    {
        // Decode outside the lock - it can take a while.
        auto loaded = AudioFileLoader::load (juce::File (p.path), getSampleRate());
        if (! loaded.has_value())
        {
            ++missing;
            continue;
        }

        const juce::ScopedLock sl (getCallbackLock());
        if (p.track < session_.getNumTracks())
            if (auto* a = dynamic_cast<AudioClip*> (session_.getTrack (p.track).getClip (p.row)); a != nullptr && a->getFilePath() == p.path)
                a->setSample (std::move (loaded->sample));
    }

    if (missing > 0)
        lastPerformanceResult_ = juce::String (missing) + (missing == 1 ? " audio file" : " audio files") + " couldn't be loaded";
}

void ReaperLooperProcessor::timerCallback()
{
    refreshRoutedColumns();

    // Fallback for when REAPER stops calling processBlock() once the
    // transport stops (it can, depending on its "idle FX" settings): the
    // take would otherwise sit unwritten until playback resumed. Holding
    // the callback lock means the audio thread isn't in processBlock, so
    // touching the recorder here is safe.
    if (! capturingPerformance_.load() || ! reaperApi_.isConnected())
        return;

    const auto& f = reaperApi_.getFunctions();
    if (f.getPlayStateEx == nullptr || (f.getPlayStateEx (reaperApi_.getHostProject()) & 1) != 0)
        return;

    const juce::ScopedLock sl (getCallbackLock());
    if (performanceRecorder_.isRecording())
        finishPerformanceTake (lastBlockEndQn_);
}

void ReaperLooperProcessor::handleAsyncUpdate()
{
    if (needsSampleReload_.exchange (false))
    {
        {
            const juce::ScopedLock sl (getCallbackLock());
            const double sr = getSampleRate();
            for (int t = 0; t < session_.getNumTracks(); ++t)
                for (int r = 0; r < session_.getTrack (t).getNumRows(); ++r)
                    if (auto* a = dynamic_cast<AudioClip*> (session_.getTrack (t).getClip (r)); a != nullptr && a->hasSample()
                        && std::abs (a->getSample()->sampleRate - sr) > 0.5)
                        a->setSample (nullptr);
        }
        reloadAudioSamples();
    }

    std::vector<PerformanceTake> takes;
    {
        const juce::SpinLock::ScopedLockType sl (finishedTakesLock_);
        takes.swap (finishedTakes_);
    }
    if (takes.empty())
        return;

    if (! reaperApi_.isConnected())
    {
        lastPerformanceResult_ = "Not connected to REAPER - performance not written";
        return;
    }

    PerformanceWriter::Result total;
    for (const auto& take : takes)
    {
        const auto r = PerformanceWriter::writeTake (reaperApi_.getFunctions(), reaperApi_.getHostProject(),
                                                     reaperApi_.getHostTrack(), take);
        total.itemsCreated += r.itemsCreated;
        total.segmentsUnrouted += r.segmentsUnrouted;
    }

    lastPerformanceResult_ = "Recorded " + juce::String (total.itemsCreated) + (total.itemsCreated == 1 ? " clip" : " clips");
    if (total.segmentsUnrouted > 0)
        lastPerformanceResult_ << " (" << total.segmentsUnrouted << " from unrouted columns skipped)";
}

HostTransportState ReaperLooperProcessor::getLastTransportState() const noexcept
{
    const juce::SpinLock::ScopedLockType sl (transportStateLock_);
    return lastTransportState_;
}

juce::AudioProcessorEditor* ReaperLooperProcessor::createEditor()
{
    return new ReaperLooperEditor (*this);
}

void ReaperLooperProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    PluginState::Settings settings;
    settings.cellEditorMode = cellEditorMode_.load();

    juce::ValueTree tree;
    {
        // The plugin wrapper holds this lock around processBlock(), so the
        // audio thread can't be mutating Session while we read it.
        const juce::ScopedLock sl (getCallbackLock());
        tree = PluginState::toValueTree (session_, settings);
    }

    if (auto xml = tree.createXml())
        copyXmlToBinary (*xml, destData);
}

void ReaperLooperProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr)
        return;

    const auto tree = juce::ValueTree::fromXml (*xml);
    PluginState::Settings settings;
    bool restored = false;
    {
        const juce::ScopedLock sl (getCallbackLock());
        restored = PluginState::fromValueTree (tree, session_, settings);
        if (restored)
        {
            viewport_.clampTo (session_.getNumTracks(), session_.getNumRows());
            trackOutputs_.clear(); // stale per-column events from the old grid
        }
    }

    if (restored)
    {
        cellEditorMode_.store (settings.cellEditorMode);
        reloadAudioSamples();
        refreshRoutedColumns();
    }
    // On failure the default grid is kept rather than loading a partial one.
}

} // namespace reaperlooper

//==============================================================================
// This creates new instances of the plugin.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new reaperlooper::ReaperLooperProcessor();
}
