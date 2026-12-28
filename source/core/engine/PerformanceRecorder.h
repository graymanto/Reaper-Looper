#pragma once

#include "../session/Session.h"
#include <array>
#include <vector>

namespace reaperlooper
{

/** One note as it was actually heard, in absolute project quarter notes. */
struct RecordedNote
{
    int pitch { 60 };
    int velocity { 100 };
    int channel { 1 };
    double startQn { 0.0 };
    double endQn { 0.0 };
};

/** One uninterrupted stretch of one clip playing in one column - becomes one timeline item. */
struct RecordedSegment
{
    int column { -1 };
    int row { -1 };
    juce::String clipName;
    double startQn { 0.0 };
    double endQn { 0.0 };
    std::vector<RecordedNote> notes;

    // Audio clips (notes stay empty):
    bool isAudio { false };
    juce::String audioPath;
    double originalBpm { 120.0 };
    double sourceStartBeat { 0.0 }; ///< Where in the clip's own loop (clip-local beats) the segment starts.
};

struct PerformanceTake
{
    std::vector<RecordedSegment> segments;
    bool isEmpty() const noexcept { return segments.empty(); }
};

/**
 * Record Performance (plan phase 7): records what each grid column
 * actually plays - including follow actions, legato, gate and repeat - as
 * a take of per-clip segments, for the REAPER adapter to write onto the
 * timeline as MIDI items.
 *
 * Audio thread only. Call captureBlock() once per block after
 * Session::processBlock() and before the per-column buffers are merged
 * and cleared. A segment starts and ends exactly on the beat a clip
 * launched/stopped (Track::getActiveSinceBeat/getLastStopBeat), not on a
 * block boundary, so items line up with REAPER's bar grid. Relaunching
 * the same clip (Trigger/Repeat) continues the segment rather than
 * splitting it into many tiny items.
 *
 * Vectors grow as notes arrive, so a long take can allocate on the audio
 * thread occasionally; start() reserves generously to keep that rare.
 */
class PerformanceRecorder
{
public:
    bool isRecording() const noexcept { return recording_; }

    /** Begins a new, empty take. Any segments already playing are picked up from `blockStartQn` on the next captureBlock(). */
    void start (double blockStartQn);

    void captureBlock (const Session& session, const std::vector<juce::MidiBuffer>& trackOutputs,
                       double blockStartQn, double beatsPerSample, int numSamples);

    /** Closes every open segment and note at `endQn` and returns the take. The recorder is idle afterwards. */
    PerformanceTake finish (double endQn);

private:
    struct OpenNote { double startQn { -1.0 }; int velocity { 0 }; };

    struct ColumnState
    {
        int segmentIndex { -1 }; ///< Into take_.segments, or -1 when nothing is playing.
        int row { -1 };
        std::array<std::array<OpenNote, 128>, 16> open {}; ///< [channel-1][pitch]
    };

    void openSegment (int column, int row, const juce::String& name, double startQn);
    void closeSegment (int column, double endQn);
    void closeNote (ColumnState& c, int channel, int pitch, double endQn);
    void handleEvent (int column, const juce::MidiMessage& msg, double qn);

    bool recording_ { false };
    PerformanceTake take_;
    std::vector<ColumnState> columns_;
};

} // namespace reaperlooper
