#include "AudioTempoGuess.h"
#include <cmath>
#include <regex>

namespace reaperlooper::AudioTempoGuess
{

namespace
{
    bool plausible (double bpm) noexcept { return bpm >= 40.0 && bpm <= 300.0; }
}

double tempoFromFileName (const juce::String& fileName)
{
    static const std::regex re (R"((\d{2,3}(?:\.\d+)?)\s*[-_ ]?\s*bpm)", std::regex::icase);
    const auto name = fileName.toStdString();
    std::smatch m;
    if (std::regex_search (name, m, re))
    {
        const double bpm = std::stod (m[1].str());
        if (plausible (bpm))
            return bpm;
    }
    return 0.0;
}

Result guess (double durationSeconds, double metadataBpm, const juce::String& fileName,
              double hostBpm, double beatsPerBar)
{
    Result r;
    const double bar = beatsPerBar > 0.0 ? beatsPerBar : 4.0;
    const double host = plausible (hostBpm) ? hostBpm : 120.0;

    if (plausible (metadataBpm))
    {
        r.originalBpm = metadataBpm;
        r.source = Result::Source::Metadata;
    }
    else if (const double fromName = tempoFromFileName (fileName); fromName > 0.0)
    {
        r.originalBpm = fromName;
        r.source = Result::Source::FileName;
    }
    else if (durationSeconds > 0.0)
    {
        const double barsAtHost = durationSeconds * host / 60.0 / bar;
        const double bars = std::pow (2.0, std::round (std::log2 (juce::jmax (1.0, barsAtHost))));
        r.originalBpm = bars * bar * 60.0 / durationSeconds;
        r.source = Result::Source::Duration;
    }

    double beats = durationSeconds * r.originalBpm / 60.0;
    if (const double whole = std::round (beats); whole >= 1.0 && std::abs (beats - whole) <= 0.02 * whole)
        beats = whole;
    r.lengthBeats = juce::jmax (0.25, beats);
    return r;
}

} // namespace reaperlooper::AudioTempoGuess
