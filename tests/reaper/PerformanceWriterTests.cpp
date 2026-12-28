#include <catch2/catch_all.hpp>
#include "reaper/PerformanceWriter.h"
#include "reaper/TrackRouter.h"
#include "FakeReaper.h"

using namespace reaperlooper;

namespace
{
    RecordedSegment segment (int column, double start, double end, juce::String name = {})
    {
        RecordedSegment s;
        s.column = column;
        s.row = 0;
        s.clipName = std::move (name);
        s.startQn = start;
        s.endQn = end;
        return s;
    }
}

TEST_CASE ("destinationForChannel finds the track a column's channel is routed to", "[reaper][router]")
{
    FakeReaper::reset();
    const auto f = FakeReaper::makeFunctions();
    auto* host = FakeReaper::world().addTrack ("Looper");
    auto* bass = FakeReaper::world().addTrack ("Bass");
    auto* keys = FakeReaper::world().addTrack ("Keys");

    TrackRouter::routeColumnToTrack (f, nullptr, FakeReaper::toHandle (host), FakeReaper::toHandle (bass), 1);
    TrackRouter::routeColumnToTrack (f, nullptr, FakeReaper::toHandle (host), FakeReaper::toHandle (keys), 3);

    REQUIRE (TrackRouter::destinationForChannel (f, FakeReaper::toHandle (host), 1) == FakeReaper::toHandle (bass));
    REQUIRE (TrackRouter::destinationForChannel (f, FakeReaper::toHandle (host), 3) == FakeReaper::toHandle (keys));
    REQUIRE (TrackRouter::destinationForChannel (f, FakeReaper::toHandle (host), 2) == nullptr);
}

TEST_CASE ("writeTake creates one named item per segment on the routed track", "[reaper][perfwriter]")
{
    FakeReaper::reset();
    const auto f = FakeReaper::makeFunctions();
    auto* host = FakeReaper::world().addTrack ("Looper");
    auto* bass = FakeReaper::world().addTrack ("Bass");
    TrackRouter::routeColumnToTrack (f, nullptr, FakeReaper::toHandle (host), FakeReaper::toHandle (bass), 1);

    PerformanceTake take;
    auto verse = segment (0, 4.0, 12.0, "Verse");
    verse.notes.push_back ({ 60, 100, 1, 4.0, 5.0 });
    verse.notes.push_back ({ 62, 90, 1, 11.5, 13.0 }); // overhangs the segment end
    take.segments.push_back (verse);
    take.segments.push_back (segment (0, 12.0, 16.0, "Chorus"));

    const auto undoBefore = FakeReaper::world().undoEndCount;
    const auto result = PerformanceWriter::writeTake (f, nullptr, FakeReaper::toHandle (host), take);

    REQUIRE (result.itemsCreated == 2);
    REQUIRE (result.segmentsUnrouted == 0);

    const auto& items = FakeReaper::world().items;
    REQUIRE (items.size() == 2);
    REQUIRE (items[0]->track == bass);
    REQUIRE (items[0]->startQn == Catch::Approx (4.0));
    REQUIRE (items[0]->endQn == Catch::Approx (12.0));
    REQUIRE (items[0]->take->name == "Verse");
    REQUIRE (items[1]->take->name == "Chorus");

    // Fake ppq == project QN (identity conversions - see FakeReaper.h).
    const auto& notes = items[0]->take->notes;
    REQUIRE (notes.size() == 2);
    REQUIRE (notes[0].startPpq == Catch::Approx (4.0));
    REQUIRE (notes[0].chan == 1);
    REQUIRE (notes[1].endPpq == Catch::Approx (12.0)); // clipped to the item

    REQUIRE (FakeReaper::world().undoEndCount == undoBefore + 1); // one undo step for the whole take
    REQUIRE (FakeReaper::world().lastUndoDescription.contains ("record performance"));
    REQUIRE (FakeReaper::world().updateArrangeCalls == 1);
}

TEST_CASE ("writeTake skips and counts segments from unrouted columns", "[reaper][perfwriter]")
{
    FakeReaper::reset();
    const auto f = FakeReaper::makeFunctions();
    auto* host = FakeReaper::world().addTrack ("Looper");
    auto* keys = FakeReaper::world().addTrack ("Keys");
    TrackRouter::routeColumnToTrack (f, nullptr, FakeReaper::toHandle (host), FakeReaper::toHandle (keys), 2);

    PerformanceTake take;
    take.segments.push_back (segment (0, 0.0, 4.0)); // column 1: unrouted
    take.segments.push_back (segment (1, 0.0, 4.0)); // column 2: -> Keys

    const auto result = PerformanceWriter::writeTake (f, nullptr, FakeReaper::toHandle (host), take);
    REQUIRE (result.itemsCreated == 1);
    REQUIRE (result.segmentsUnrouted == 1);
    REQUIRE (FakeReaper::world().items[0]->track == keys);
}

TEST_CASE ("writeTake does nothing for an empty take or when not connected", "[reaper][perfwriter]")
{
    FakeReaper::reset();
    auto* host = FakeReaper::world().addTrack ("Looper");

    PerformanceTake take;
    take.segments.push_back (segment (0, 0.0, 4.0));

    REQUIRE (PerformanceWriter::writeTake (ReaperFunctions {}, nullptr, FakeReaper::toHandle (host), take).itemsCreated == 0);
    REQUIRE (PerformanceWriter::writeTake (FakeReaper::makeFunctions(), nullptr, FakeReaper::toHandle (host), PerformanceTake {}).itemsCreated == 0);
    REQUIRE (FakeReaper::world().undoBeginCount == 0);
}

TEST_CASE ("writeTake writes an audio clip's segment as a looped audio item at the right loop point", "[reaper][perfwriter][audio]")
{
    FakeReaper::reset();
    const auto f = FakeReaper::makeFunctions(); // the fake's tempo is 120 (no tempo map), times == QN
    auto* host = FakeReaper::world().addTrack ("Looper");
    auto* drums = FakeReaper::world().addTrack ("Drums");
    TrackRouter::routeColumnToTrack (f, nullptr, FakeReaper::toHandle (host), FakeReaper::toHandle (drums), 1);

    PerformanceTake take;
    auto seg = segment (0, 8.0, 16.0, "Break");
    seg.isAudio = true;
    seg.audioPath = "/loops/break_90bpm.wav";
    seg.originalBpm = 90.0;
    seg.sourceStartBeat = 3.0;
    take.segments.push_back (seg);

    const auto result = PerformanceWriter::writeTake (f, nullptr, FakeReaper::toHandle (host), take);
    REQUIRE (result.itemsCreated == 1);

    const auto& item = *FakeReaper::world().items[0];
    REQUIRE (item.track == drums);
    REQUIRE (item.values.at ("D_POSITION") == Catch::Approx (8.0));
    REQUIRE (item.values.at ("D_LENGTH") == Catch::Approx (8.0));
    REQUIRE (item.values.at ("B_LOOPSRC") == Catch::Approx (1.0));
    REQUIRE (item.take->sourcePath == "/loops/break_90bpm.wav");
    REQUIRE (item.take->name == "Break");
    REQUIRE (item.take->values.at ("D_PLAYRATE") == Catch::Approx (120.0 / 90.0));
    REQUIRE (item.take->values.at ("B_PPITCH") == Catch::Approx (1.0));
    REQUIRE (item.take->values.at ("D_STARTOFFS") == Catch::Approx (3.0 * 60.0 / 90.0)); // 3 beats into the file
    REQUIRE (item.take->notes.empty());
}

TEST_CASE ("writeTake skips an audio segment whose file is gone", "[reaper][perfwriter][audio]")
{
    FakeReaper::reset();
    const auto f = FakeReaper::makeFunctions();
    auto* host = FakeReaper::world().addTrack ("Looper");
    auto* drums = FakeReaper::world().addTrack ("Drums");
    TrackRouter::routeColumnToTrack (f, nullptr, FakeReaper::toHandle (host), FakeReaper::toHandle (drums), 1);
    FakeReaper::world().missingFiles.add ("/gone.wav");

    PerformanceTake take;
    auto seg = segment (0, 0.0, 4.0);
    seg.isAudio = true;
    seg.audioPath = "/gone.wav";
    take.segments.push_back (seg);

    REQUIRE (PerformanceWriter::writeTake (f, nullptr, FakeReaper::toHandle (host), take).itemsCreated == 0);
    REQUIRE (FakeReaper::world().items.empty());
}
