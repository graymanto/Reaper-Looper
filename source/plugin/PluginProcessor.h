#pragma once

#include <JuceHeader.h>
#include "reaper/ReaperApi.h"
#include "core/session/Session.h"
#include "core/controller/GridViewport.h"
#include "LaunchpadController.h"
#include "UiEventQueue.h"
#include "ClipEditCommitQueue.h"
#include "reaper/ReaperCellSync.h"
#include "core/engine/PerformanceRecorder.h"
#include <array>

namespace reaperlooper
{

/**
 * The plugin. Owns the Session (the user's actual working grid - grown
 * and edited via the UI/hardware, not a fixed test fixture any more now
 * that Phase 4 gives it a real UI) and everything that feeds it:
 *  - LaunchpadController, for APC mini mk2 input/LEDs (Phase 3).
 *  - UiEventQueue, the equivalent path for mouse input from the grid UI
 *    (Phase 4) - see that class's doc comment for why mouse clicks can't
 *    just call into Session directly from the message thread.
 *  - ReaperApi/TransportBridge, for REAPER's live transport/tempo map.
 *
 * `viewport_` is the single shared GridViewport both the hardware
 * controller and the UI render through - panning it (via the UI's paging
 * buttons, queued like everything else) moves both in lockstep.
 *
 * Its MIDI output carries every grid column on that column's own channel
 * (MidiOutputMerger), which the column's REAPER send filters on
 * (TrackRouter). Audio clips play out of 17 stereo buses: bus 0 ("Main",
 * channels 1-2) mixes every column that isn't routed anywhere, so clips
 * are audible before routing; bus N (channels 2N+1/2N+2) is column N's
 * own output, carried to its routed track by the same send as its MIDI.
 */
class ReaperLooperProcessor final : public juce::AudioProcessor,
                                    private juce::AsyncUpdater,
                                    private juce::Timer
{
public:
    ReaperLooperProcessor();
    ~ReaperLooperProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    //==============================================================================
    const juce::String getName() const override { return "ReaperLooper"; }

    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }

    static constexpr int kNumAudioColumns = 16;
    double getTailLengthSeconds() const override { return 0.0; }

    //==============================================================================
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    //==============================================================================
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    /** Gives the JUCE VST3 wrapper access to ReaperApi::setIHostApplication(). */
    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return &reaperApi_; }

    const ReaperApi& getReaperApi() const noexcept { return reaperApi_; }
    LaunchpadController& getLaunchpadController() noexcept { return launchpadController_; }
    const LaunchpadController& getLaunchpadController() const noexcept { return launchpadController_; }
    const Session& getSession() const noexcept { return session_; }
    const GridViewport& getViewport() const noexcept { return viewport_; }
    UiEventQueue& getUiEventQueue() noexcept { return uiEventQueue_; }
    ClipEditCommitQueue& getClipEditCommitQueue() noexcept { return clipEditCommitQueue_; }
    ReaperCellSync& getReaperCellSync() noexcept { return reaperCellSync_; }

    /** Saved with the project. Message thread only in practice; atomic so getStateInformation can read it from anywhere. */
    CellEditorMode getCellEditorMode() const noexcept { return cellEditorMode_.load(); }
    void setCellEditorMode (CellEditorMode m) noexcept { cellEditorMode_.store (m); }

    /** Record Performance. Arming is message-thread; capture runs on the audio thread while armed and REAPER is playing; the take is written to the timeline (message thread) when playback stops, the playhead jumps (loop/seek), or it's disarmed. */
    void setPerformanceArmed (bool armed) noexcept { performanceArmed_.store (armed); }
    bool isPerformanceArmed() const noexcept { return performanceArmed_.load(); }
    bool isCapturingPerformance() const noexcept { return capturingPerformance_.load(); }
    /** Re-reads which columns are routed to a REAPER track (so their audio leaves on their own bus, not the main mix). Message thread; call after changing routing. */
    void refreshRoutedColumns();

    /** Attaches decoded audio to every audio clip that's missing it (e.g. after loading a project). Message thread. */
    void reloadAudioSamples();

    /** A short summary of the most recent write, e.g. "Recorded 3 clips". Message thread. */
    juce::String getLastPerformanceResult() const { return lastPerformanceResult_; }

    /** A thread-safe snapshot of the transport read during the most recent processBlock() - safe to poll from the UI thread. */
    HostTransportState getLastTransportState() const noexcept;

private:
    static BusesProperties makeBuses();
    void autoDetectApcMiniMk2();
    void ensureTrackOutputs();
    void updatePerformanceRecording (const HostTransportState& transport, int numSamples);
    void finishPerformanceTake (double endQn);
    void handleAsyncUpdate() override;
    void timerCallback() override;
    void dispatchUiEvents (const HostTransportState& transport);
    void dispatchClipEditCommits();

    ReaperApi reaperApi_;
    Session session_;
    GridViewport viewport_;
    LaunchpadController launchpadController_;
    UiEventQueue uiEventQueue_;
    ClipEditCommitQueue clipEditCommitQueue_;
    ReaperCellSync reaperCellSync_;
    std::vector<juce::MidiBuffer> trackOutputs_;
    juce::MidiBuffer liveInput_;
    std::atomic<CellEditorMode> cellEditorMode_ { CellEditorMode::BuiltIn };

    PerformanceRecorder performanceRecorder_;
    std::atomic<bool> performanceArmed_ { false };
    std::atomic<bool> capturingPerformance_ { false };
    double lastBlockEndQn_ { 0.0 };
    juce::SpinLock finishedTakesLock_;
    std::vector<PerformanceTake> finishedTakes_; ///< Audio thread -> message thread hand-off.
    juce::String lastPerformanceResult_;

    std::atomic<bool> needsSampleReload_ { false }; ///< Samples decoded at a different rate than the one we're now running at.
    std::atomic<juce::uint32> routedColumnsMask_ { 0 }; ///< Bit N set = column N routed (first 16 columns).
    std::array<juce::AudioBuffer<float>, kNumAudioColumns> columnAudioViews_; ///< Re-pointed into the block's output each processBlock - never own data.
    std::array<juce::AudioBuffer<float>*, kNumAudioColumns> columnAudioPtrs_ {};

    mutable juce::SpinLock transportStateLock_;
    HostTransportState lastTransportState_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReaperLooperProcessor)
};

} // namespace reaperlooper
