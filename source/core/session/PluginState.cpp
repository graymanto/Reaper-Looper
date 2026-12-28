#include "PluginState.h"
#include "ProjectSerializer.h"

namespace reaperlooper::PluginState
{

namespace
{
    const juce::Identifier kRoot ("ReaperLooperState");
    const juce::Identifier kVersion ("version");
    const juce::Identifier kCellEditorMode ("cellEditorMode");
    constexpr int kStateVersion = 1;
}

juce::ValueTree toValueTree (const Session& session, const Settings& settings)
{
    juce::ValueTree tree (kRoot);
    tree.setProperty (kVersion, kStateVersion, nullptr);
    tree.setProperty (kCellEditorMode, settings.cellEditorMode == CellEditorMode::ReaperNative ? "reaper" : "builtin", nullptr);
    tree.appendChild (ProjectSerializer::sessionToValueTree (session), nullptr);
    return tree;
}

bool fromValueTree (const juce::ValueTree& tree, Session& session, Settings& settings, juce::String* errorMessage)
{
    if (! tree.hasType (kRoot))
    {
        if (errorMessage != nullptr)
            *errorMessage = "Not a ReaperLooper plugin state.";
        return false;
    }

    const auto sessionTree = tree.getChildWithName ("Session");
    if (! ProjectSerializer::validateValueTree (sessionTree, errorMessage))
        return false;

    session.fromValueTree (sessionTree);
    settings.cellEditorMode = tree.getProperty (kCellEditorMode).toString() == "reaper" ? CellEditorMode::ReaperNative
                                                                                          : CellEditorMode::BuiltIn;
    return true;
}

} // namespace reaperlooper::PluginState
