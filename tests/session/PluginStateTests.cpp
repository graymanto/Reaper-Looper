#include <catch2/catch_all.hpp>
#include "core/session/PluginState.h"
#include "core/model/MidiClip.h"

using namespace reaperlooper;

TEST_CASE ("PluginState round-trips the grid and the editor mode", "[pluginstate]")
{
    Session original;
    for (int i = 0; i < 3; ++i) original.addTrack();
    for (int i = 0; i < 5; ++i) original.addScene();

    auto clip = std::make_unique<MidiClip>();
    clip->setLengthBeats (8.0);
    clip->addNote ({ 64, 90, 1, 1.0, 0.5 });
    original.getTrack (2).setClip (4, std::move (clip));

    PluginState::Settings settings;
    settings.cellEditorMode = CellEditorMode::ReaperNative;

    // Through XML, the same as getStateInformation/setStateInformation's binary form would.
    const auto xml = PluginState::toValueTree (original, settings).toXmlString();

    Session restored;
    PluginState::Settings restoredSettings;
    REQUIRE (PluginState::fromValueTree (juce::ValueTree::fromXml (xml), restored, restoredSettings));

    REQUIRE (restoredSettings.cellEditorMode == CellEditorMode::ReaperNative);
    REQUIRE (restored.getNumTracks() == 3);
    REQUIRE (restored.getNumRows() == 5);

    const auto* restoredClip = dynamic_cast<const MidiClip*> (restored.getTrack (2).getClip (4));
    REQUIRE (restoredClip != nullptr);
    REQUIRE (restoredClip->getLengthBeats() == Catch::Approx (8.0));
    REQUIRE (restoredClip->getNotes().size() == 1);
    REQUIRE (restoredClip->getNotes()[0].pitch == 64);
}

TEST_CASE ("PluginState rejects foreign state and leaves everything untouched", "[pluginstate]")
{
    Session session;
    session.addTrack();
    PluginState::Settings settings;
    settings.cellEditorMode = CellEditorMode::ReaperNative;

    juce::String error;
    REQUIRE_FALSE (PluginState::fromValueTree (juce::ValueTree ("SomethingElse"), session, settings, &error));
    REQUIRE (error.isNotEmpty());

    juce::ValueTree badVersion ("ReaperLooperState");
    juce::ValueTree s ("Session");
    s.setProperty ("version", 99, nullptr);
    badVersion.appendChild (s, nullptr);
    REQUIRE_FALSE (PluginState::fromValueTree (badVersion, session, settings));

    REQUIRE (session.getNumTracks() == 1);
    REQUIRE (settings.cellEditorMode == CellEditorMode::ReaperNative);
}
