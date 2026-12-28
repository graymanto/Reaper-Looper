#include <catch2/catch_all.hpp>
#include "core/model/AudioClip.h"
#include "core/model/AudioTempoGuess.h"
#include "core/model/ClipFactory.h"
#include "core/session/Track.h"

using namespace reaperlooper;

namespace
{
    /** A mono ramp: frame n has value n / numFrames, so the rendered value says exactly which frame played. */
    AudioSamplePtr rampSample (int numFrames, double sampleRate)
    {
        auto s = std::make_shared<AudioSample>();
        s->sampleRate = sampleRate;
        s->buffer.setSize (1, numFrames);
        for (int i = 0; i < numFrames; ++i)
            s->buffer.setSample (0, i, static_cast<float> (i) / static_cast<float> (numFrames));
        return s;
    }

    HostTransportState playingAt (double qn, double bpm)
    {
        HostTransportState t;
        t.bpm = bpm;
        t.isPlaying = true;
        t.positionQuarterNotes = qn;
        t.barIndex = static_cast<int> (qn / 4.0);
        t.barStartQuarterNotes = t.barIndex * 4.0;
        return t;
    }
}

TEST_CASE ("VarispeedStretcher reads the requested positions and adds into the output", "[audio]")
{
    const auto s = rampSample (1000, 1000.0);
    VarispeedStretcher v;

    juce::AudioBuffer<float> out (2, 4);
    out.clear();
    out.setSample (0, 0, 1.0f); // pre-existing content must be kept (added to)

    v.render (*s, 100.0, 2.0, 1000.0, out, 0, 4); // frames 100, 102, 104, 106
    REQUIRE (out.getSample (0, 0) == Catch::Approx (1.0f + 0.100f));
    REQUIRE (out.getSample (0, 3) == Catch::Approx (0.106f));
    REQUIRE (out.getSample (1, 3) == Catch::Approx (0.106f)); // mono source -> both channels
}

TEST_CASE ("VarispeedStretcher wraps at the loop length and is silent past the sample's end", "[audio]")
{
    const auto s = rampSample (100, 1000.0);
    VarispeedStretcher v;
    juce::AudioBuffer<float> out (2, 3);

    out.clear();
    v.render (*s, 49.0, 1.0, 50.0, out, 0, 3); // 49, then wraps to 0, 1
    REQUIRE (out.getSample (0, 0) == Catch::Approx (0.49f));
    REQUIRE (out.getSample (0, 1) == Catch::Approx (0.0f));
    REQUIRE (out.getSample (0, 2) == Catch::Approx (0.01f));

    out.clear();
    v.render (*s, 150.0, 1.0, 200.0, out, 0, 3); // loop longer than the file
    REQUIRE (out.getMagnitude (0, 3) == 0.0f);
}

TEST_CASE ("An audio clip plays in time with the host tempo", "[audio]")
{
    // File made at 60 bpm, 1000 Hz: one beat = 1000 source frames. Host at
    // 120 bpm, 1000 Hz: one output sample = 0.002 beats = 2 source frames.
    Track track;
    track.prepare (1000.0);
    auto clip = std::make_unique<AudioClip>();
    clip->setOriginalBpm (60.0);
    clip->setLengthBeats (4.0);
    clip->setSample (rampSample (4000, 1000.0));
    clip->setQuantizeOverride (LaunchQuantize::None);
    track.setClip (0, std::move (clip));

    juce::MidiBuffer midi;
    track.handlePadDownImmediate (0, playingAt (0.0, 120.0), midi);

    juce::AudioBuffer<float> out (2, 100);
    out.clear();
    track.processBlock (midi, 100, playingAt (0.5, 120.0), &out); // clip-local beat 0.5 -> frame 500

    REQUIRE (out.getSample (0, 0) == Catch::Approx (500.0f / 4000.0f));
    REQUIRE (out.getSample (0, 10) == Catch::Approx (520.0f / 4000.0f));
    REQUIRE (midi.isEmpty()); // audio clips make no MIDI
}

TEST_CASE ("An audio clip without its sample attached is silent, and round-trips its settings", "[audio]")
{
    AudioClip clip;
    clip.setFilePath ("/loops/drums.wav");
    clip.setOriginalBpm (93.5);
    clip.setLengthBeats (8.0);
    clip.setName ("drums");

    auto restored = ClipFactory::fromValueTree (clip.toValueTree());
    auto* a = dynamic_cast<AudioClip*> (restored.get());
    REQUIRE (a != nullptr);
    REQUIRE (a->getFilePath() == "/loops/drums.wav");
    REQUIRE (a->getOriginalBpm() == Catch::Approx (93.5));
    REQUIRE (a->getLengthBeats() == Catch::Approx (8.0));
    REQUIRE (a->getName() == "drums");
    REQUIRE_FALSE (a->hasSample());

    VarispeedStretcher v;
    juce::AudioBuffer<float> out (2, 16);
    out.clear();
    a->renderAudio (v, out, ClipBlockContext { 0.0, 1.0, 0, 16, 0.001 });
    REQUIRE (out.getMagnitude (0, 16) == 0.0f);
}

TEST_CASE ("Tempo guessing prefers metadata, then the file name, then whole bars", "[audio][tempo]")
{
    using S = AudioTempoGuess::Result::Source;

    auto r = AudioTempoGuess::guess (2.0, 120.0, "loop_90bpm.wav", 100.0, 4.0);
    REQUIRE (r.source == S::Metadata);
    REQUIRE (r.originalBpm == Catch::Approx (120.0));
    REQUIRE (r.lengthBeats == Catch::Approx (4.0));

    r = AudioTempoGuess::guess (2.0, 0.0, "Drums 90 BPM.wav", 100.0, 4.0);
    REQUIRE (r.source == S::FileName);
    REQUIRE (r.originalBpm == Catch::Approx (90.0));
    REQUIRE (r.lengthBeats == Catch::Approx (3.0));

    // 4.1 s at a 120 bpm host is ~2.05 bars -> 2 bars -> 8 beats in 4.1 s.
    r = AudioTempoGuess::guess (4.1, 0.0, "untitled.wav", 120.0, 4.0);
    REQUIRE (r.source == S::Duration);
    REQUIRE (r.lengthBeats == Catch::Approx (8.0));
    REQUIRE (r.originalBpm == Catch::Approx (8.0 * 60.0 / 4.1));
}

TEST_CASE ("Tempo in file names", "[audio][tempo]")
{
    REQUIRE (AudioTempoGuess::tempoFromFileName ("bass-128-bpm.wav") == Catch::Approx (128.0));
    REQUIRE (AudioTempoGuess::tempoFromFileName ("Pad_92.5BPM_Cmin.aif") == Catch::Approx (92.5));
    REQUIRE (AudioTempoGuess::tempoFromFileName ("kick_808.wav") == 0.0);
    REQUIRE (AudioTempoGuess::tempoFromFileName ("loop 999bpm.wav") == 0.0); // implausible
}
