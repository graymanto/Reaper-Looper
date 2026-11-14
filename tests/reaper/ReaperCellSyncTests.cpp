#include <catch2/catch_all.hpp>
#include "reaper/ReaperCellSync.h"
#include "FakeReaper.h"

using namespace reaperlooper;

namespace
{
    std::vector<MidiNote> twoNotes()
    {
        MidiNote a; a.pitch = 60; a.velocity = 100; a.channel = 1; a.startBeat = 0.0; a.lengthBeats = 1.0;
        MidiNote b; b.pitch = 64; b.velocity = 90; b.channel = 1; b.startBeat = 2.0; b.lengthBeats = 0.5;
        return { a, b };
    }
}

TEST_CASE ("syncNotesToItem creates a muted shadow track on first use", "[reaper][cellsync]")
{
    FakeReaper::reset();
    ReaperCellSync sync;
    const auto f = FakeReaper::makeFunctions();

    sync.syncNotesToItem (f, nullptr, 0, 0, twoNotes(), 4.0);

    REQUIRE (FakeReaper::world().tracks.size() == 1);
    REQUIRE (FakeReaper::world().tracks[0]->muted);
    REQUIRE (FakeReaper::world().tracks[0]->name.isNotEmpty());
}

TEST_CASE ("syncNotesToItem reuses the same shadow track for multiple cells", "[reaper][cellsync]")
{
    FakeReaper::reset();
    ReaperCellSync sync;
    const auto f = FakeReaper::makeFunctions();

    sync.syncNotesToItem (f, nullptr, 0, 0, twoNotes(), 4.0);
    sync.syncNotesToItem (f, nullptr, 1, 3, twoNotes(), 4.0);

    REQUIRE (FakeReaper::world().tracks.size() == 1); // not one per cell
    REQUIRE (FakeReaper::world().items.size() == 2);  // one item per cell
}

TEST_CASE ("syncNotesToItem writes notes whose relative ppq spacing matches the source notes", "[reaper][cellsync]")
{
    // The fake's time/ppq/QN conversions are identity (see FakeReaper.h) -
    // this verifies ReaperCellSync's orchestration (which project QN each
    // note maps to, relative to the item's own slot), not REAPER's real
    // tick scaling, which is REAPER's own responsibility.
    FakeReaper::reset();
    ReaperCellSync sync;
    const auto f = FakeReaper::makeFunctions();

    auto* take = sync.syncNotesToItem (f, nullptr, 0, 0, twoNotes(), 4.0);
    REQUIRE (take != nullptr);

    auto* fakeTake = FakeReaper::fromHandle (take);
    REQUIRE (fakeTake->notes.size() == 2);

    const auto& n0 = fakeTake->notes[0];
    const auto& n1 = fakeTake->notes[1];
    REQUIRE (n1.startPpq - n0.startPpq == Catch::Approx (2.0)); // matches the 2.0-beat gap between the two source notes
    REQUIRE (n0.endPpq - n0.startPpq == Catch::Approx (1.0));
    REQUIRE (n1.endPpq - n1.startPpq == Catch::Approx (0.5));
    REQUIRE (n0.pitch == 60);
    REQUIRE (n1.pitch == 64);
}

TEST_CASE ("syncNotesToItem replaces rather than accumulates when called again for the same cell", "[reaper][cellsync]")
{
    FakeReaper::reset();
    ReaperCellSync sync;
    const auto f = FakeReaper::makeFunctions();

    sync.syncNotesToItem (f, nullptr, 0, 0, twoNotes(), 4.0);
    REQUIRE (FakeReaper::world().items.size() == 1);

    std::vector<MidiNote> oneNote { MidiNote { 72, 80, 1, 0.0, 1.0 } };
    sync.syncNotesToItem (f, nullptr, 0, 0, oneNote, 4.0);

    REQUIRE (FakeReaper::world().items.size() == 1); // old one deleted, not left behind
    REQUIRE (FakeReaper::world().items[0]->take->notes.size() == 1);
}

TEST_CASE ("readNotesFromItem round-trips exactly what was synced", "[reaper][cellsync]")
{
    FakeReaper::reset();
    ReaperCellSync sync;
    const auto f = FakeReaper::makeFunctions();

    const auto original = twoNotes();
    sync.syncNotesToItem (f, nullptr, 2, 5, original, 4.0);

    const auto readBack = sync.readNotesFromItem (f, 2, 5);
    REQUIRE (readBack.size() == 2);
    REQUIRE (readBack[0].pitch == original[0].pitch);
    REQUIRE (readBack[0].startBeat == Catch::Approx (original[0].startBeat));
    REQUIRE (readBack[0].lengthBeats == Catch::Approx (original[0].lengthBeats));
    REQUIRE (readBack[1].startBeat == Catch::Approx (original[1].startBeat));
    REQUIRE (readBack[1].lengthBeats == Catch::Approx (original[1].lengthBeats));
}

TEST_CASE ("readNotesFromItem returns empty for a cell that has never been synced", "[reaper][cellsync]")
{
    FakeReaper::reset();
    ReaperCellSync sync;
    REQUIRE (sync.readNotesFromItem (FakeReaper::makeFunctions(), 0, 0).empty());
}

TEST_CASE ("openNativeEditor selects the cell's item and invokes the open-MIDI-editor action", "[reaper][cellsync]")
{
    FakeReaper::reset();
    ReaperCellSync sync;
    const auto f = FakeReaper::makeFunctions();

    sync.syncNotesToItem (f, nullptr, 0, 0, twoNotes(), 4.0);
    sync.openNativeEditor (f, nullptr, 0, 0);

    REQUIRE (FakeReaper::world().selectAllCalls == 1);
    REQUIRE (FakeReaper::world().lastSelectedItem == FakeReaper::toHandle (FakeReaper::world().items[0].get()));
    REQUIRE (FakeReaper::world().lastSelectedValue);
    REQUIRE (FakeReaper::world().mainOnCommandCalls == 1);
    REQUIRE (FakeReaper::world().lastCommandId == 40153);
}

TEST_CASE ("openNativeEditor is a no-op for a cell with no item yet", "[reaper][cellsync]")
{
    FakeReaper::reset();
    ReaperCellSync sync;
    sync.openNativeEditor (FakeReaper::makeFunctions(), nullptr, 0, 0);

    REQUIRE (FakeReaper::world().selectAllCalls == 0);
    REQUIRE (FakeReaper::world().mainOnCommandCalls == 0);
}

TEST_CASE ("hasItem reflects whether a cell has been synced", "[reaper][cellsync]")
{
    FakeReaper::reset();
    ReaperCellSync sync;
    const auto f = FakeReaper::makeFunctions();

    REQUIRE_FALSE (sync.hasItem (0, 0));
    sync.syncNotesToItem (f, nullptr, 0, 0, twoNotes(), 4.0);
    REQUIRE (sync.hasItem (0, 0));
    REQUIRE_FALSE (sync.hasItem (0, 1));
}

TEST_CASE ("ReaperCellSync functions are safe no-ops when not connected to REAPER", "[reaper][cellsync]")
{
    ReaperCellSync sync;
    const ReaperFunctions empty;

    REQUIRE (sync.syncNotesToItem (empty, nullptr, 0, 0, twoNotes(), 4.0) == nullptr);
    REQUIRE (sync.readNotesFromItem (empty, 0, 0).empty());
    sync.openNativeEditor (empty, nullptr, 0, 0); // just must not crash
    SUCCEED ("no crash");
}
