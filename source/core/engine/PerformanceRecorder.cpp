#include "PerformanceRecorder.h"
#include "../model/AudioClip.h"
#include <cmath>

namespace reaperlooper
{

void PerformanceRecorder::start (double blockStartQn)
{
    juce::ignoreUnused (blockStartQn);
    recording_ = true;
    take_ = {};
    take_.segments.reserve (256);
    for (auto& c : columns_)
        c = ColumnState {};
}

void PerformanceRecorder::openSegment (int column, int row, const juce::String& name, double startQn)
{
    RecordedSegment seg;
    seg.column = column;
    seg.row = row;
    seg.clipName = name;
    seg.startQn = startQn;
    seg.endQn = startQn;
    seg.notes.reserve (512);
    take_.segments.push_back (std::move (seg));

    auto& c = columns_[static_cast<size_t> (column)];
    c.segmentIndex = static_cast<int> (take_.segments.size()) - 1;
    c.row = row;
}

void PerformanceRecorder::closeNote (ColumnState& c, int channel, int pitch, double endQn)
{
    auto& n = c.open[static_cast<size_t> (channel - 1)][static_cast<size_t> (pitch)];
    if (n.startQn < 0.0 || c.segmentIndex < 0)
        return;

    RecordedNote rn;
    rn.pitch = pitch;
    rn.velocity = n.velocity;
    rn.channel = channel;
    rn.startQn = n.startQn;
    rn.endQn = juce::jmax (n.startQn + 1.0e-4, endQn);
    take_.segments[static_cast<size_t> (c.segmentIndex)].notes.push_back (rn);
    n = OpenNote {};
}

void PerformanceRecorder::closeSegment (int column, double endQn)
{
    auto& c = columns_[static_cast<size_t> (column)];
    if (c.segmentIndex < 0)
        return;

    for (int ch = 1; ch <= 16; ++ch)
        for (int p = 0; p < 128; ++p)
            closeNote (c, ch, p, endQn);

    auto& seg = take_.segments[static_cast<size_t> (c.segmentIndex)];
    seg.endQn = juce::jmax (seg.startQn, endQn);

    c.segmentIndex = -1;
    c.row = -1;
}

void PerformanceRecorder::handleEvent (int column, const juce::MidiMessage& msg, double qn)
{
    auto& c = columns_[static_cast<size_t> (column)];
    const int ch = msg.getChannel();
    if (ch < 1 || ch > 16 || c.segmentIndex < 0)
        return;

    if (msg.isNoteOn())
    {
        closeNote (c, ch, msg.getNoteNumber(), qn); // retrigger of a still-sounding pitch
        c.open[static_cast<size_t> (ch - 1)][static_cast<size_t> (msg.getNoteNumber())] = { qn, msg.getVelocity() };
    }
    else if (msg.isNoteOff())
    {
        closeNote (c, ch, msg.getNoteNumber(), qn);
    }
    else if (msg.isAllNotesOff() || msg.isAllSoundOff())
    {
        for (int p = 0; p < 128; ++p)
            closeNote (c, ch, p, qn);
    }
}

void PerformanceRecorder::captureBlock (const Session& session, const std::vector<juce::MidiBuffer>& trackOutputs,
                                        double blockStartQn, double beatsPerSample, int numSamples)
{
    if (! recording_)
        return;

    const int numColumns = juce::jmin (session.getNumTracks(), static_cast<int> (trackOutputs.size()));
    if (static_cast<int> (columns_.size()) < numColumns)
        columns_.resize (static_cast<size_t> (numColumns));

    const double blockEndQn = blockStartQn + beatsPerSample * numSamples;
    const double halfSample = beatsPerSample * 0.5;

    for (int col = 0; col < numColumns; ++col)
    {
        const auto& track = session.getTrack (col);
        auto& c = columns_[static_cast<size_t> (col)];

        const int nowSlot = track.getActiveSlot();
        const bool changed = nowSlot != c.row;

        // Where this block's change (if any) happened. Clamped into the
        // block so a stale beat (e.g. after clearClip) can't reach back.
        double boundary = blockStartQn;
        if (changed)
        {
            const double reported = nowSlot >= 0 ? track.getActiveSinceBeat() : track.getLastStopBeat();
            boundary = juce::jlimit (blockStartQn, blockEndQn, reported); // also covers "already playing when recording started"
        }

        bool transitioned = ! changed;
        auto doTransition = [&]
        {
            closeSegment (col, boundary);
            if (nowSlot >= 0)
            {
                const auto* clip = track.getClip (nowSlot);
                openSegment (col, nowSlot, clip != nullptr ? clip->getName() : juce::String(), boundary);

                if (const auto* audio = dynamic_cast<const AudioClip*> (clip))
                {
                    auto& seg = take_.segments.back();
                    seg.isAudio = true;
                    seg.audioPath = audio->getFilePath();
                    seg.originalBpm = audio->getOriginalBpm();
                    const double len = audio->getLengthBeats();
                    const double local = std::fmod (boundary - track.getActiveLoopAnchorBeat(), len);
                    seg.sourceStartBeat = local < 0.0 ? local + len : local;
                }
            }
            transitioned = true;
        };

        for (const auto metadata : trackOutputs[static_cast<size_t> (col)])
        {
            const double qn = blockStartQn + metadata.samplePosition * beatsPerSample;
            const auto msg = metadata.getMessage();

            // The old clip's own note-offs at the boundary belong to it;
            // the new clip's first notes belong to the new segment.
            if (! transitioned && qn >= boundary - halfSample && ! (msg.isNoteOff() || msg.isAllNotesOff() || msg.isAllSoundOff()))
                doTransition();

            handleEvent (col, msg, qn);
        }

        if (! transitioned)
            doTransition();

        if (c.segmentIndex >= 0)
            take_.segments[static_cast<size_t> (c.segmentIndex)].endQn = blockEndQn;
    }
}

PerformanceTake PerformanceRecorder::finish (double endQn)
{
    if (recording_)
        for (int col = 0; col < static_cast<int> (columns_.size()); ++col)
            closeSegment (col, endQn);

    // Drop zero-length, silent segments (a clip launched and stopped
    // within one block). Done here rather than in closeSegment so the
    // other columns' segment indices stay valid while recording.
    auto& segs = take_.segments;
    segs.erase (std::remove_if (segs.begin(), segs.end(),
                                [] (const RecordedSegment& s) { return s.endQn - s.startQn < 1.0e-6 && s.notes.empty(); }),
                segs.end());

    recording_ = false;
    auto result = std::move (take_);
    take_ = {};
    return result;
}

} // namespace reaperlooper
