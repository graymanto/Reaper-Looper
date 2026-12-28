#include <catch2/catch_all.hpp>
#include "core/engine/PerformanceRecorder.h"
#include "core/model/MidiClip.h"
#include "core/model/AudioClip.h"

using namespace reaperlooper;

namespace
{
    // 1000 samples per beat (sampleRate 1000, 60 bpm); 4/4 bars.
    constexpr double kSampleRate = 1000.0;
    constexpr int kBlock = 250;
    constexpr double kBeatsPerSample = 0.001;

    HostTransportState transportAt (double qn)
    {
        HostTransportState t;
        t.bpm = 60.0;
        t.isPlaying = true;
        t.positionQuarterNotes = qn;
        t.barIndex = static_cast<int> (qn / 4.0);
        t.barStartQuarterNotes = t.barIndex * 4.0;
        t.barLengthQuarterNotes = 4.0;
        return t;
    }

    /** A 4-beat clip with a 1-beat note on beats 0 and 2. */
    std::unique_ptr<MidiClip> makeClip (const juce::String& name, int pitch)
    {
        auto clip = std::make_unique<MidiClip>();
        clip->setLengthBeats (4.0);
        clip->setName (name);
        clip->addNote ({ pitch, 100, 1, 0.0, 1.0 });
        clip->addNote ({ pitch, 100, 1, 2.0, 1.0 });
        return clip;
    }

    struct Rig
    {
        Session session;
        std::vector<juce::MidiBuffer> outs;
        PerformanceRecorder rec;
        double qn { 0.0 };

        Rig()
        {
            session.prepare (kSampleRate);
            session.addTrack();
            session.addTrack();
            session.addScene();
            session.addScene();
            session.getTrack (0).setClip (0, makeClip ("Verse", 60));
            session.getTrack (0).setClip (1, makeClip ("Chorus", 67));
            outs.resize (2);
        }

        void padDown (int track, int row) { session.getTrack (track).handlePadDown (row, transportAt (qn), outs[(size_t) track]); }
        void stop (int track) { session.getTrack (track).queueStopAll (transportAt (qn)); }

        void runUntil (double endQn)
        {
            while (qn < endQn - 1.0e-9)
            {
                session.processBlock (outs, kBlock, transportAt (qn), juce::MidiBuffer());
                rec.captureBlock (session, outs, qn, kBeatsPerSample, kBlock);
                for (auto& b : outs) b.clear();
                qn += kBlock * kBeatsPerSample;
            }
        }
    };
}

TEST_CASE ("A quantized launch records one segment starting exactly on the bar", "[recorder]")
{
    Rig r;
    r.runUntil (2.0);
    r.rec.start (r.qn);
    r.padDown (0, 0);          // quantized to bar 2 (qn 4.0)
    r.runUntil (12.0);
    const auto take = r.rec.finish (r.qn);

    REQUIRE (take.segments.size() == 1);
    const auto& seg = take.segments[0];
    REQUIRE (seg.column == 0);
    REQUIRE (seg.row == 0);
    REQUIRE (seg.clipName == "Verse");
    REQUIRE (seg.startQn == Catch::Approx (4.0));
    REQUIRE (seg.endQn == Catch::Approx (12.0));

    REQUIRE (seg.notes.size() == 4); // beats 4, 6, 8, 10
    for (size_t i = 0; i < 4; ++i)
    {
        REQUIRE (seg.notes[i].startQn == Catch::Approx (4.0 + 2.0 * (double) i));
        REQUIRE (seg.notes[i].endQn - seg.notes[i].startQn == Catch::Approx (1.0).margin (kBeatsPerSample * 1.5)); // engine may place a note-off one sample early at a block edge
        REQUIRE (seg.notes[i].pitch == 60);
    }
}

TEST_CASE ("Switching clips splits the recording at the launch boundary", "[recorder]")
{
    Rig r;
    r.rec.start (r.qn);
    r.padDown (0, 0);
    r.runUntil (5.0);
    r.padDown (0, 1);          // takes over at qn 8.0
    r.runUntil (12.0);
    const auto take = r.rec.finish (r.qn);

    REQUIRE (take.segments.size() == 2);
    REQUIRE (take.segments[0].clipName == "Verse");
    REQUIRE (take.segments[0].startQn == Catch::Approx (0.0));
    REQUIRE (take.segments[0].endQn == Catch::Approx (8.0));
    REQUIRE (take.segments[1].clipName == "Chorus");
    REQUIRE (take.segments[1].startQn == Catch::Approx (8.0));
    REQUIRE (take.segments[1].endQn == Catch::Approx (12.0));

    // Every note lands in the segment it was played in.
    for (const auto& n : take.segments[0].notes) { REQUIRE (n.pitch == 60); REQUIRE (n.endQn <= 8.0 + 1e-9); }
    for (const auto& n : take.segments[1].notes) { REQUIRE (n.pitch == 67); REQUIRE (n.startQn >= 8.0 - 1e-9); }
    REQUIRE (take.segments[1].notes.size() == 2); // beats 8 and 10
}

TEST_CASE ("A quantized stop ends the segment on the bar", "[recorder]")
{
    Rig r;
    r.rec.start (r.qn);
    r.padDown (0, 0);
    r.runUntil (5.0);
    r.stop (0);                // stops at qn 8.0
    r.runUntil (12.0);
    const auto take = r.rec.finish (r.qn);

    REQUIRE (take.segments.size() == 1);
    REQUIRE (take.segments[0].endQn == Catch::Approx (8.0));
}

TEST_CASE ("A clip already playing when recording starts is picked up from that point", "[recorder]")
{
    Rig r;
    r.padDown (0, 0);
    r.runUntil (5.0);
    r.rec.start (r.qn);
    r.runUntil (9.0);
    const auto take = r.rec.finish (r.qn);

    REQUIRE (take.segments.size() == 1);
    REQUIRE (take.segments[0].startQn == Catch::Approx (5.0));
    REQUIRE (take.segments[0].endQn == Catch::Approx (9.0));
    // The note sounding at 4-5 started before recording; 6-7 and 8-9 are inside.
    REQUIRE (take.segments[0].notes.size() == 2);
}

TEST_CASE ("finish() closes notes still sounding and leaves the recorder idle", "[recorder]")
{
    Rig r;
    r.rec.start (r.qn);
    r.padDown (0, 0);
    r.runUntil (0.5);          // mid-way through the first 1-beat note
    const auto take = r.rec.finish (r.qn);

    REQUIRE_FALSE (r.rec.isRecording());
    REQUIRE (take.segments.size() == 1);
    REQUIRE (take.segments[0].notes.size() == 1);
    REQUIRE (take.segments[0].notes[0].endQn == Catch::Approx (0.5));
}

TEST_CASE ("Columns that never play produce no segments", "[recorder]")
{
    Rig r;
    r.rec.start (r.qn);
    r.runUntil (8.0);
    REQUIRE (r.rec.finish (r.qn).isEmpty());
}

TEST_CASE ("An audio clip's segment records its file and where in its loop it started", "[recorder][audio]")
{
    Rig r;
    auto audio = std::make_unique<AudioClip>();
    audio->setName ("Break");
    audio->setFilePath ("/loops/break.wav");
    audio->setOriginalBpm (90.0);
    audio->setLengthBeats (8.0);
    r.session.getTrack (1).setClip (0, std::move (audio));

    r.padDown (1, 0);          // launches at qn 0
    r.runUntil (5.0);
    r.rec.start (r.qn);        // joins 5 beats into its 8-beat loop
    r.runUntil (9.0);
    const auto take = r.rec.finish (r.qn);

    REQUIRE (take.segments.size() == 1);
    const auto& seg = take.segments[0];
    REQUIRE (seg.isAudio);
    REQUIRE (seg.audioPath == "/loops/break.wav");
    REQUIRE (seg.originalBpm == Catch::Approx (90.0));
    REQUIRE (seg.startQn == Catch::Approx (5.0));
    REQUIRE (seg.sourceStartBeat == Catch::Approx (5.0));
    REQUIRE (seg.notes.empty());
}
