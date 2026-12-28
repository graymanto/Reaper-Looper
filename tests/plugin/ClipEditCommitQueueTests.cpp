#include <catch2/catch_all.hpp>
#include "plugin/ClipEditCommitQueue.h"

using namespace reaperlooper;

TEST_CASE ("ClipEditCommitQueue drains commits in push order with their notes intact", "[plugin][commitqueue]")
{
    ClipEditCommitQueue q;

    ClipEditCommit a;
    a.track = 0; a.row = 1; a.lengthBeats = 4.0;
    a.notes.push_back ({ 60, 100, 1, 0.0, 1.0 });

    ClipEditCommit b;
    b.track = 2; b.row = 3; b.lengthBeats = 8.0;

    q.push (std::move (a));
    q.push (std::move (b));

    const auto drained = q.drain();
    REQUIRE (drained.size() == 2);
    REQUIRE (drained[0].track == 0);
    REQUIRE (drained[0].row == 1);
    REQUIRE (drained[0].notes.size() == 1);
    REQUIRE (drained[0].notes[0].pitch == 60);
    REQUIRE (drained[1].track == 2);
    REQUIRE (drained[1].lengthBeats == Catch::Approx (8.0));

    REQUIRE (q.drain().empty());
}

TEST_CASE ("ClipEditCommitQueue::drain on an empty queue returns an empty vector", "[plugin][commitqueue]")
{
    ClipEditCommitQueue q;
    REQUIRE (q.drain().empty());
}
