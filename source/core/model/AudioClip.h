#pragma once

#include "Clip.h"
#include "AudioSample.h"

namespace reaperlooper
{

class AudioStretcher;

/**
 * A clip that plays an audio file, in time with the host tempo.
 *
 * `originalBpm` is the tempo the file was made at; playback speed is
 * hostBpm / originalBpm, applied by the Track's AudioStretcher (REAPER's
 * time-stretcher in production, so pitch is kept). The clip's loop length
 * is in beats like any clip, so it launches, loops and follows actions on
 * the same bar grid as MIDI clips.
 *
 * Only the file path, tempo and length are serialized; the decoded audio
 * is attached separately (setSample) by whoever can read audio files -
 * the core can't. Until then the clip plays silence.
 */
class AudioClip final : public Clip
{
public:
    AudioClip() = default;

    double getLengthBeats() const noexcept override { return lengthBeats_; }
    void setLengthBeats (double beats) noexcept { lengthBeats_ = juce::jmax (0.25, beats); }

    juce::String getTypeId() const override { return "Audio"; }

    /** The file types audio clips accept (by extension): wav, aif(f), flac, mp3, ogg. */
    static bool isSupportedFileName (const juce::String& path)
    {
        for (auto* ext : { ".wav", ".aif", ".aiff", ".flac", ".mp3", ".ogg" })
            if (path.endsWithIgnoreCase (ext))
                return true;
        return false;
    }

    const juce::String& getFilePath() const noexcept { return filePath_; }
    void setFilePath (juce::String path) { filePath_ = std::move (path); }

    double getOriginalBpm() const noexcept { return originalBpm_; }
    void setOriginalBpm (double bpm) noexcept { originalBpm_ = juce::jlimit (20.0, 999.0, bpm); }

    /** Call only while the audio thread isn't processing this clip (callback lock, or from the audio thread itself). */
    void setSample (AudioSamplePtr s) noexcept { sample_ = std::move (s); }
    bool hasSample() const noexcept { return sample_ != nullptr; }
    const AudioSamplePtr& getSample() const noexcept { return sample_; }

    void collectMidi (juce::MidiBuffer&, const ClipBlockContext&) const override {}
    void renderAudio (AudioStretcher& stretcher, juce::AudioBuffer<float>& out, const ClipBlockContext& ctx) const override;

    juce::ValueTree toValueTree() const override;
    void fromValueTree (const juce::ValueTree& tree) override;

private:
    juce::String filePath_;
    double originalBpm_ { 120.0 };
    double lengthBeats_ { 4.0 };
    AudioSamplePtr sample_;
};

} // namespace reaperlooper
