#include "ReaperStretcher.h"
#include "sdk/ReaperPitchShift.h"
#include <cmath>
#include <mutex>

static_assert (sizeof (ReaSample) == sizeof (double), "ReaperStretcher's scratch buffer assumes 8-byte ReaSample");

namespace reaperlooper
{

namespace
{
    constexpr int kChunk = 512;            // frames per feed/pull step
    constexpr int kMaxStepsPerBlock = 256; // safety valve against a stretcher that never produces output

    double wrap (double pos, double len) noexcept
    {
        if (len <= 0.0)
            return pos;
        pos = std::fmod (pos, len);
        return pos < 0.0 ? pos + len : pos;
    }
}

std::unique_ptr<AudioStretcher> ReaperStretcher::create (const ReaperFunctions& f)
{
    if (f.reaperGetPitchShiftAPI == nullptr)
        return nullptr;
    auto* ps = f.reaperGetPitchShiftAPI (REAPER_PITCHSHIFT_API_VER);
    if (ps == nullptr)
        return nullptr;
    return std::unique_ptr<AudioStretcher> (new ReaperStretcher (ps));
}

ReaperStretcher::ReaperStretcher (IReaperPitchShift* ps) : ps_ (ps)
{
    scratch_.resize (static_cast<size_t> (kChunk) * 2);
}

ReaperStretcher::~ReaperStretcher()
{
    delete ps_; // the API hands ownership to the caller
}

void ReaperStretcher::configure (double tempo)
{
    ps_->set_srate (sampleRate_);
    ps_->set_nch (2);
    ps_->set_shift (1.0);
    ps_->set_tempo (tempo);
    tempo_ = tempo;
}

void ReaperStretcher::prepare (double outputSampleRate)
{
    sampleRate_ = outputSampleRate > 0.0 ? outputSampleRate : 44100.0;

    // Every instance at the same rate has the same latency, so measure it
    // once per rate and reuse it. That matters: tracks added while playing
    // are prepared on the audio thread, where probing would glitch.
    static std::mutex cacheLock;
    static double cachedRate = 0.0;
    static int cachedLatency = -1;
    {
        const std::lock_guard<std::mutex> g (cacheLock);
        if (cachedLatency >= 0 && std::abs (cachedRate - sampleRate_) < 0.5)
        {
            latencyFrames_ = cachedLatency;
            ps_->Reset();
            primed_ = false;
            return;
        }
    }

    // Measure the stretcher's latency: push silence through at tempo 1 and
    // see how many output frames are still owed once it has settled.
    ps_->Reset();
    configure (1.0);
    constexpr int kProbeFrames = 32768;
    int fed = 0, got = 0;
    while (fed < kProbeFrames)
    {
        auto* in = ps_->GetBuffer (kChunk);
        std::fill (in, in + kChunk * 2, 0.0);
        ps_->BufferDone (kChunk);
        fed += kChunk;
        for (int k; (k = ps_->GetSamples (kChunk, scratch_.data())) > 0;)
            got += k;
    }
    latencyFrames_ = juce::jlimit (0, kProbeFrames / 2, fed - got);
    {
        const std::lock_guard<std::mutex> g (cacheLock);
        cachedRate = sampleRate_;
        cachedLatency = latencyFrames_;
    }
    ps_->Reset();
    primed_ = false;
}

void ReaperStretcher::feed (const AudioSample& sample, int frames, double loopLengthFrames)
{
    auto* in = ps_->GetBuffer (frames);
    const int n = sample.getNumFrames();
    const int chans = sample.buffer.getNumChannels();
    const float* l = sample.buffer.getReadPointer (0);
    const float* r = sample.buffer.getReadPointer (chans > 1 ? 1 : 0);

    for (int i = 0; i < frames; ++i)
    {
        const int idx = static_cast<int> (wrap (feedPos_ + i, loopLengthFrames));
        const bool inside = idx >= 0 && idx < n;
        in[2 * i] = inside ? l[idx] : 0.0f;
        in[2 * i + 1] = inside ? r[idx] : 0.0f;
    }

    ps_->BufferDone (frames);
    feedPos_ = wrap (feedPos_ + frames, loopLengthFrames);
}

int ReaperStretcher::pull (float* outL, float* outR, int frames, bool discard)
{
    const int k = ps_->GetSamples (juce::jmin (frames, kChunk), scratch_.data());
    if (! discard)
        for (int i = 0; i < k; ++i)
        {
            outL[i] += static_cast<float> (scratch_[static_cast<size_t> (2 * i)]);
            outR[i] += static_cast<float> (scratch_[static_cast<size_t> (2 * i + 1)]);
        }
    return k;
}

void ReaperStretcher::prime (const AudioSample& sample, double startFrame, double loopLengthFrames, double tempo)
{
    ps_->Reset();
    configure (tempo);

    // Output frame t corresponds to input frame (t - latency) * tempo. So
    // feed from `preRoll` source frames before the start (context, so the
    // stretcher isn't starting cold on the downbeat), and discard the
    // first latency + preRoll / tempo output frames: the next one out is
    // the start position.
    const int preRoll = static_cast<int> (std::ceil (latencyFrames_ * tempo));
    feedPos_ = wrap (startFrame - preRoll, loopLengthFrames);

    int toDiscard = latencyFrames_ + static_cast<int> (std::round (preRoll / tempo));
    for (int steps = 0; toDiscard > 0 && steps < kMaxStepsPerBlock * 4; ++steps)
    {
        const int k = pull (nullptr, nullptr, toDiscard, true);
        if (k > 0) { toDiscard -= k; continue; }
        feed (sample, kChunk, loopLengthFrames);
    }

    lastSample_ = &sample;
    primed_ = true;
}

void ReaperStretcher::render (const AudioSample& sample, double sourceStartFrame, double sourceFramesPerOutputSample,
                              double loopLengthFrames, juce::AudioBuffer<float>& out, int outOffset, int numSamples)
{
    if (std::abs (sample.sampleRate - sampleRate_) > 0.5 || sourceFramesPerOutputSample <= 0.0 || loopLengthFrames <= 0.0)
    {
        fallback_.render (sample, sourceStartFrame, sourceFramesPerOutputSample, loopLengthFrames, out, outOffset, numSamples);
        return;
    }

    const double tempo = sourceFramesPerOutputSample; // same rate in and out, so this is the stretch ratio
    const double start = wrap (sourceStartFrame, loopLengthFrames);

    // How far the request is from where we'd expect to be, the short way round the loop.
    const double drift = std::abs (wrap (start - expectedPos_ + loopLengthFrames * 0.5, loopLengthFrames) - loopLengthFrames * 0.5);
    const double tolerance = juce::jmax (256.0, sampleRate_ * 0.01);

    if (! primed_ || &sample != lastSample_ || drift > tolerance)
        prime (sample, start, loopLengthFrames, tempo);
    else if (std::abs (tempo - tempo_) > 1.0e-6)
    {
        ps_->set_tempo (tempo);
        tempo_ = tempo;
    }

    float* outL = out.getWritePointer (0, outOffset);
    float* outR = out.getWritePointer (1, outOffset);
    int done = 0;
    for (int steps = 0; done < numSamples && steps < kMaxStepsPerBlock; ++steps)
    {
        const int k = pull (outL + done, outR + done, numSamples - done, false);
        if (k > 0) { done += k; continue; }
        feed (sample, kChunk, loopLengthFrames);
    }

    expectedPos_ = wrap (start + numSamples * tempo, loopLengthFrames);
}

} // namespace reaperlooper
