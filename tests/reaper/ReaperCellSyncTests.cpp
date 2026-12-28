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

    const auto readBack = sync.readNotesFromItem (f, nullptr, 2, 5);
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
    REQUIRE (sync.readNotesFromItem (FakeReaper::makeFunctions(), nullptr, 0, 0).empty());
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

    REQUIRE_FALSE (sync.hasItem (f, nullptr, 0, 0));
    sync.syncNotesToItem (f, nullptr, 0, 0, twoNotes(), 4.0);
    REQUIRE (sync.hasItem (f, nullptr, 0, 0));
    REQUIRE_FALSE (sync.hasItem (f, nullptr, 0, 1));
}

TEST_CASE ("ReaperCellSync functions are safe no-ops when not connected to REAPER", "[reaper][cellsync]")
{
    ReaperCellSync sync;
    const ReaperFunctions empty;

    REQUIRE (sync.syncNotesToItem (empty, nullptr, 0, 0, twoNotes(), 4.0) == nullptr);
    REQUIRE (sync.readNotesFromItem (empty, nullptr, 0, 0).empty());
    sync.openNativeEditor (empty, nullptr, 0, 0); // just must not crash
    SUCCEED ("no crash");
}

TEST_CASE ("A fresh ReaperCellSync relinks items a previous instance created (project reload)", "[reaper][cellsync]")
{
    FakeReaper::reset();
    const auto f = FakeReaper::makeFunctions();

    {
        ReaperCellSync before;
        before.syncNotesToItem (f, nullptr, 1, 2, twoNotes(), 4.0);
        before.syncNotesToItem (f, nullptr, 3, 0, twoNotes(), 4.0);
    } // instance gone, items remain in the "project"

    ReaperCellSync after;
    REQUIRE_FALSE (after.hasItem (f, nullptr, 1, 2));

    after.relinkOnce (f, nullptr);
    REQUIRE (after.hasItem (f, nullptr, 1, 2));
    REQUIRE (after.hasItem (f, nullptr, 3, 0));
    REQUIRE_FALSE (after.hasItem (f, nullptr, 0, 0));
    REQUIRE (after.readNotesFromItem (f, nullptr, 1, 2).size() == 2);

    // Re-syncing a relinked cell replaces its item rather than orphaning it.
    after.syncNotesToItem (f, nullptr, 1, 2, twoNotes(), 4.0);
    REQUIRE (FakeReaper::world().items.size() == 2);
}

TEST_CASE ("relinkOnce removes duplicate items claiming the same cell", "[reaper][cellsync]")
{
    FakeReaper::reset();
    const auto f = FakeReaper::makeFunctions();

    ReaperCellSync a, b;
    a.syncNotesToItem (f, nullptr, 0, 0, twoNotes(), 4.0);
    b.syncNotesToItem (f, nullptr, 0, 0, twoNotes(), 4.0);
    // b relinks before syncing, so it replaced a's item rather than adding a second one.
    REQUIRE (FakeReaper::world().items.size() == 1);

    // Force a genuine duplicate behind both instances' backs.
    auto* shadow = FakeReaper::toHandle (FakeReaper::world().tracks[0].get());
    auto* dup = FakeReaper::createNewMIDIItemInProj (shadow, 0.0, 4.0, nullptr);
    char tag[] = "0:0";
    FakeReaper::getSetMediaItemInfo_String (dup, "P_EXT:ReaperLooperCell", tag, true);
    REQUIRE (FakeReaper::world().items.size() == 2);

    ReaperCellSync c;
    c.relinkOnce (f, nullptr);
    REQUIRE (FakeReaper::world().items.size() == 1);
    REQUIRE (c.hasItem (f, nullptr, 0, 0));
}

TEST_CASE ("An item deleted in REAPER reads as missing, not as a dangling pointer", "[reaper][cellsync]")
{
    FakeReaper::reset();
    const auto f = FakeReaper::makeFunctions();
    ReaperCellSync sync;

    sync.syncNotesToItem (f, nullptr, 0, 0, twoNotes(), 4.0);
    FakeReaper::world().items.clear(); // the user deleted it

    REQUIRE_FALSE (sync.hasItem (f, nullptr, 0, 0));
    REQUIRE (sync.readNotesFromItem (f, nullptr, 0, 0).empty());
    sync.openNativeEditor (f, nullptr, 0, 0);
    REQUIRE (FakeReaper::world().mainOnCommandCalls == 0);

    // And re-syncing simply creates a new one.
    sync.syncNotesToItem (f, nullptr, 0, 0, twoNotes(), 4.0);
    REQUIRE (sync.hasItem (f, nullptr, 0, 0));
}
