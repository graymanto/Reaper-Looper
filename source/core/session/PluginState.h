#pragma once

#include "Session.h"

namespace reaperlooper
{

/**
 * Everything a plugin instance saves into the REAPER project (via
 * getStateInformation/setStateInformation): the Session grid plus
 * per-instance settings that aren't part of the musical model.
 *
 * The root "ReaperLooperState" tree wraps a ProjectSerializer-format
 * "Session" child, so the Session format keeps its own version check.
 */
namespace PluginState
{
    struct Settings
    {
        CellEditorMode cellEditorMode { CellEditorMode::BuiltIn };
    };

    juce::ValueTree toValueTree (const Session& session, const Settings& settings);

    /**
     * Restores both. On failure (wrong root, bad Session version) returns
     * false, fills errorMessage if given, and leaves BOTH session and
     * settings untouched.
     */
    bool fromValueTree (const juce::ValueTree& tree, Session& session, Settings& settings,
                        juce::String* errorMessage = nullptr);
}

} // namespace reaperlooper
