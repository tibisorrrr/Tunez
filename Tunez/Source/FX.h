#pragma once
#include "Common.h"
#include "Params.h"

// ---------------------------------------------------------------------------
// Shared types
// ---------------------------------------------------------------------------
struct Ctx
{
    double sr = 44100.0;
    double bpm = 120.0;
    double ppq = 0.0;
    bool hasPpq = false;
    bool playing = false;
};

// Snapshot of all parameter values (all normalised 0..1), read once per block.
// v[effect][param]; param 0 is always the effect's Amount.
struct P
{
    float v[NUM_FX][MAX_PARAMS] {};
    std::array<float, 16> pattern {};
};

// Smoothed value helper (avoids clicks when randomize jumps a parameter)
struct Sm
{
    juce::SmoothedValue<float> v;
    bool init = false;
    void prep (double sr, double seconds = 0.03)
    {
        v.reset (sr, seconds);
        init = false;
    }
    void set (float t)
    {
        if (! init)
        {
            v.setCurrentAndTargetValue (t);
            init = true;
        }
        else
            v.setTargetValue (t);
    }
    float next() { return v.getNextValue(); }
};

// Fractional delay line with linear interpolation
struct Dl
{
    std::vector<float> buf;
    int mask = 0, w = 0;
    void prep (int maxSamples)
    {
        int n = 1;
        while (n < maxSamples + 4)
            n <<= 1;
        buf.assign ((size_t) n, 0.f);
        mask = n - 1;
        w = 0;
    }
    void push (float x)
    {
        buf[(size_t) w] = x;
        w = (w + 1) & mask;
    }
    // d = delay in samples (>= 1)
    float read (float d) const
    {
        const float rp = (float) w - d;
        const int i0 = (int) std::floor (rp);
        const float fr = rp - (float) i0;
        const float a = buf[(size_t) (i0 & mask)];
        const float b = buf[(size_t) ((i0 + 1) & mask)];
        return a + (b - a) * fr;
    }
};

struct Effect
{
    virtual ~Effect() = default;
    virtual void prepare (double sr, int maxBlock) = 0;
    virtual void process (juce::AudioBuffer<float>& b, const Ctx& c, const P& p) = 0;
};

static constexpr float kTwoPi = juce::MathConstants<float>::twoPi;

// ---------------------------------------------------------------------------
// REVERSE: records a slice (1/16 .. 2 beats), plays the previous slice backwards
// ---------------------------------------------------------------------------
class ReverseFx : public Effect
{
public:
    void prepare (double sr, int) override
    {
        cap = (int) (sr * 10.0);
        for (int c = 0; c < 2; ++c)
        {
            rec[c].assign ((size_t) cap, 0.f);
            play[c].assign ((size_t) cap, 0.f);
        }
        len = 0;
        pos = 0;
        playLen = 0;
        sm.prep (sr);
    }

    void process (juce::AudioBuffer<float>& buf, const Ctx& c, const P& p) override
    {
        static const float beats[4] = { 0.25f, 0.5f, 1.f, 2.f };
        const int idx = juce::jmin (3, (int) (p.v[FX_REV][1] * 4.f));
        const int target = juce::jlimit (256, cap, (int) (beats[idx] * 60.0 / c.bpm * c.sr));
        if (len == 0)
            len = target;

        sm.set (p.v[FX_REV][0]);
        const int nc = juce::jmin (2, buf.getNumChannels());
        const int n = buf.getNumSamples();

        for (int i = 0; i < n; ++i)
        {
            const float a = sm.next();
            for (int ch = 0; ch < nc; ++ch)
            {
                float* d = buf.getWritePointer (ch);
                const float x = d[i];
                rec[ch][(size_t) pos] = x;
                float w = x;
                if (playLen > 0 && pos < playLen)
                {
                    const int pi = playLen - 1 - pos;
                    const float fade = juce::jmin (1.f, juce::jmin ((float) (pos + 1) / 64.f, (float) (pi + 1) / 64.f));
                    w = play[ch][(size_t) pi] * fade;
                }
                else if (playLen > 0)
                    w = 0.f;
                d[i] = x + (w - x) * a;
            }
            if (++pos >= len)
            {
                pos = 0;
                for (int ch = 0; ch < 2; ++ch)
                    std::swap (rec[ch], play[ch]);
                playLen = len;
                len = target;
            }
        }
    }

private:
    std::vector<float> rec[2], play[2];
    int cap = 1, len = 0, pos = 0, playLen = 0;
    Sm sm;
};

// ---------------------------------------------------------------------------
// REVERB (juce::Reverb added on top of the dry signal)
// ---------------------------------------------------------------------------
class ReverbFx : public Effect
{
public:
    void prepare (double sr, int maxBlock) override
    {
        reverb.setSampleRate (sr);
        reverb.reset();
        tmp.setSize (2, juce::jmax (1, maxBlock));
        sm.prep (sr);
    }

    void process (juce::AudioBuffer<float>& buf, const Ctx&, const P& p) override
    {
        const int n = buf.getNumSamples();
        const int nc = juce::jmin (2, buf.getNumChannels());
        tmp.setSize (2, n, false, false, true);
        tmp.clear();
        for (int ch = 0; ch < nc; ++ch)
            tmp.copyFrom (ch, 0, buf, ch, 0, n);
        if (nc == 1)
            tmp.copyFrom (1, 0, buf, 0, 0, n);

        juce::Reverb::Parameters rp;
        rp.roomSize = 0.3f + 0.69f * p.v[FX_VERB][1];
        rp.damping = p.v[FX_VERB][2];
        rp.wetLevel = 1.f;
        rp.dryLevel = 0.f;
        rp.width = 1.f;
        rp.freezeMode = 0.f;
        reverb.setParameters (rp);
        reverb.processStereo (tmp.getWritePointer (0), tmp.getWritePointer (1), n);

        sm.set (p.v[FX_VERB][0]);
        for (int i = 0; i < n; ++i)
        {
            const float a = sm.next() * 0.8f;
            for (int ch = 0; ch < nc; ++ch)
                buf.getWritePointer (ch)[i] += tmp.getReadPointer (ch)[i] * a;
        }
    }

private:
    juce::Reverb reverb;
    juce::AudioBuffer<float> tmp;
    Sm sm;
};

// ---------------------------------------------------------------------------
// STRETCH: granular "time stretch" / smear. The read head advances slower than
// real time, so the sound stretches out (down to near-freeze), pitch is kept.
// ---------------------------------------------------------------------------
class StretchFx : public Effect
{
public:
    void prepare (double sr, int) override
    {
        size = 1;
        while ((double) size < sr * 6.0)
            size <<= 1;
        mask = size - 1;
        for (int c = 0; c < 2; ++c)
            buf[c].assign ((size_t) size, 0.f);
        wr = size / 2;
        rd = (double) wr - 2000.0;
        counter = 0;
        for (auto& g : grains)
            g = {};
        sm.prep (sr);
    }

    void process (juce::AudioBuffer<float>& b, const Ctx& c, const P& p) override
    {
        const int grainLen = juce::jmax (64, (int) (c.sr * (0.04 + 0.16 * p.v[FX_STR][2])));
        const int hop = juce::jmax (1, grainLen / 2);
        const double speed = std::pow (0.04, (double) p.v[FX_STR][1]); // 1.0 .. 0.04

        sm.set (p.v[FX_STR][0]);
        const int nc = juce::jmin (2, b.getNumChannels());
        const int n = b.getNumSamples();

        for (int i = 0; i < n; ++i)
        {
            for (int ch = 0; ch < nc; ++ch)
                buf[ch][(size_t) (wr & mask)] = b.getReadPointer (ch)[i];
            ++wr;

            const double lag = (double) wr - rd;
            if (lag < (double) (grainLen + 2) || lag > (double) (size - grainLen * 2 - 8))
                rd = (double) (wr - grainLen - 2);

            if (counter % hop == 0)
            {
                for (auto& g : grains)
                    if (! g.on)
                    {
                        g.start = (int64_t) rd;
                        g.age = 0;
                        g.on = true;
                        break;
                    }
            }
            ++counter;
            rd += speed;

            float o[2] = { 0.f, 0.f };
            for (auto& g : grains)
            {
                if (! g.on)
                    continue;
                const float w = 0.5f - 0.5f * std::cos (kTwoPi * (float) g.age / (float) grainLen);
                const size_t idx = (size_t) ((g.start + g.age) & mask);
                for (int ch = 0; ch < nc; ++ch)
                    o[ch] += buf[ch][idx] * w;
                if (++g.age >= grainLen)
                    g.on = false;
            }

            const float a = sm.next();
            for (int ch = 0; ch < nc; ++ch)
            {
                float* d = b.getWritePointer (ch);
                d[i] = d[i] + (o[ch] - d[i]) * a;
            }
        }
    }

private:
    struct Grain
    {
        int64_t start = 0;
        int age = 0;
        bool on = false;
    };
    std::vector<float> buf[2];
    int size = 1, mask = 0;
    int64_t wr = 0, counter = 0;
    double rd = 0;
    Grain grains[4];
    Sm sm;
};

// ---------------------------------------------------------------------------
// FLANGER
// ---------------------------------------------------------------------------
class FlangerFx : public Effect
{
public:
    void prepare (double sr, int) override
    {
        for (auto& d : dl)
            d.prep ((int) (sr * 0.03));
        sm.prep (sr);
        phase = 0.f;
    }

    void process (juce::AudioBuffer<float>& b, const Ctx& c, const P& p) override
    {
        const float rate = 0.05f * std::pow (80.f, p.v[FX_FL][1]);
        const float depthMs = 0.2f + p.v[FX_FL][2] * 5.f;
        const float baseMs = 0.4f;
        const float fb = (p.v[FX_FL][3] - 0.5f) * 1.8f;
        const float inc = rate / (float) c.sr;

        sm.set (p.v[FX_FL][0]);
        const int nc = juce::jmin (2, b.getNumChannels());
        const int n = b.getNumSamples();

        for (int i = 0; i < n; ++i)
        {
            const float a = sm.next();
            for (int ch = 0; ch < nc; ++ch)
            {
                float* d = b.getWritePointer (ch);
                const float x = d[i];
                const float lfo = std::sin (kTwoPi * (phase + 0.25f * (float) ch));
                const float del = (baseMs + depthMs * (0.5f + 0.5f * lfo)) * 0.001f * (float) c.sr;
                const float y = dl[ch].read (del);
                dl[ch].push (x + fb * y);
                d[i] = (x + a * y) / (1.f + 0.5f * a);
            }
            phase += inc;
            if (phase >= 1.f)
                phase -= 1.f;
        }
    }

private:
    Dl dl[2];
    Sm sm;
    float phase = 0.f;
};

// ---------------------------------------------------------------------------
// FLANGUS: flanger + chorus hybrid (3 modulated taps per channel)
// ---------------------------------------------------------------------------
class FlangusFx : public Effect
{
public:
    void prepare (double sr, int) override
    {
        for (auto& d : dl)
            d.prep ((int) (sr * 0.05));
        sm.prep (sr);
        phase = 0.f;
    }

    void process (juce::AudioBuffer<float>& b, const Ctx& c, const P& p) override
    {
        const float rate = 0.05f * std::pow (60.f, p.v[FX_FG][1]);
        const float depthMs = 0.5f + p.v[FX_FG][2] * 3.f;
        static const float baseMs[3] = { 6.f, 9.f, 12.f };
        const float inc = rate / (float) c.sr;

        sm.set (p.v[FX_FG][0]);
        const int nc = juce::jmin (2, b.getNumChannels());
        const int n = b.getNumSamples();

        for (int i = 0; i < n; ++i)
        {
            const float a = sm.next();
            for (int ch = 0; ch < nc; ++ch)
            {
                float* d = b.getWritePointer (ch);
                const float x = d[i];
                float sum = 0.f, first = 0.f;
                for (int v = 0; v < 3; ++v)
                {
                    const float ph = phase + (float) v / 3.f + 0.5f * (float) ch;
                    const float lfo = std::sin (kTwoPi * ph);
                    const float del = (baseMs[v] + depthMs * lfo) * 0.001f * (float) c.sr;
                    const float y = dl[ch].read (del);
                    if (v == 0)
                        first = y;
                    sum += y;
                }
                dl[ch].push (x + 0.35f * first);
                d[i] = (x + a * sum * 0.6f) / (1.f + 0.6f * a);
            }
            phase += inc;
            if (phase >= 1.f)
                phase -= 1.f;
        }
    }

private:
    Dl dl[2];
    Sm sm;
    float phase = 0.f;
};

// ---------------------------------------------------------------------------
// FILTER (LP / BP / HP with a moving cutoff)
// ---------------------------------------------------------------------------
class FilterFx : public Effect
{
public:
    void prepare (double sr, int maxBlock) override
    {
        juce::dsp::ProcessSpec spec { sr, (juce::uint32) juce::jmax (1, maxBlock), 2 };
        f.prepare (spec);
        f.reset();
        sm.prep (sr);
        phase = 0.f;
    }

    void process (juce::AudioBuffer<float>& b, const Ctx& c, const P& p) override
    {
        using T = juce::dsp::StateVariableTPTFilterType;
        f.setType (p.v[FX_FLT][4] < 0.34f ? T::lowpass : (p.v[FX_FLT][4] < 0.67f ? T::bandpass : T::highpass));
        f.setResonance (0.6f + p.v[FX_FLT][2] * 8.f);

        const float baseHz = 40.f * std::pow (400.f, p.v[FX_FLT][1]);
        const float octaves = p.v[FX_FLT][3] * 3.f;
        const float lfoHz = 0.2f + p.v[FX_FLT][3] * 3.5f;
        const float inc = lfoHz / (float) c.sr;
        const float maxHz = (float) juce::jmin (18000.0, c.sr * 0.45);

        sm.set (p.v[FX_FLT][0]);
        const int nc = juce::jmin (2, b.getNumChannels());
        const int n = b.getNumSamples();

        for (int i = 0; i < n; ++i)
        {
            if ((i & 7) == 0)
            {
                const float fc = baseHz * std::pow (2.f, octaves * std::sin (kTwoPi * phase));
                f.setCutoffFrequency (juce::jlimit (20.f, maxHz, fc));
            }
            const float a = sm.next();
            for (int ch = 0; ch < nc; ++ch)
            {
                float* d = b.getWritePointer (ch);
                const float x = d[i];
                const float w = f.processSample (ch, x);
                d[i] = x + (w - x) * a;
            }
            phase += inc;
            if (phase >= 1.f)
                phase -= 1.f;
        }
    }

private:
    juce::dsp::StateVariableTPTFilter<float> f;
    Sm sm;
    float phase = 0.f;
};

// ---------------------------------------------------------------------------
// CRUSH (bit + sample-rate reduction)
// ---------------------------------------------------------------------------
class CrushFx : public Effect
{
public:
    void prepare (double sr, int) override
    {
        sm.prep (sr);
        for (int c = 0; c < 2; ++c)
        {
            held[c] = 0.f;
            cnt[c] = 0;
        }
    }

    void process (juce::AudioBuffer<float>& b, const Ctx&, const P& p) override
    {
        const float bits = 16.f - p.v[FX_CR][1] * 13.f;
        const float levels = std::pow (2.f, bits - 1.f);
        const int down = 1 + (int) (p.v[FX_CR][2] * 15.f);

        sm.set (p.v[FX_CR][0]);
        const int nc = juce::jmin (2, b.getNumChannels());
        const int n = b.getNumSamples();

        for (int i = 0; i < n; ++i)
        {
            const float a = sm.next();
            for (int ch = 0; ch < nc; ++ch)
            {
                float* d = b.getWritePointer (ch);
                const float x = d[i];
                if (cnt[ch] <= 0)
                {
                    held[ch] = std::round (x * levels) / levels;
                    cnt[ch] = down;
                }
                --cnt[ch];
                d[i] = x + (held[ch] - x) * a;
            }
        }
    }

private:
    Sm sm;
    float held[2] {};
    int cnt[2] {};
};

// ---------------------------------------------------------------------------
// GATE: tempo-synced 16-step random pattern
// ---------------------------------------------------------------------------
class GateFx : public Effect
{
public:
    void prepare (double sr, int) override
    {
        sm.prep (sr);
        gain = 1.f;
        freePpq = 0.0;
        coef = 1.f - std::exp (-1.f / (0.002f * (float) sr));
    }

    void process (juce::AudioBuffer<float>& b, const Ctx& c, const P& p) override
    {
        static const double beats[4] = { 0.125, 0.25, 0.5, 1.0 };
        const int idx = juce::jmin (3, (int) (p.v[FX_GT][1] * 4.f));
        const double step = beats[idx];
        const double perSample = c.bpm / 60.0 / c.sr;

        double ppq = (c.hasPpq && c.playing) ? c.ppq : freePpq;
        sm.set (p.v[FX_GT][0]);
        const int nc = juce::jmin (2, b.getNumChannels());
        const int n = b.getNumSamples();

        for (int i = 0; i < n; ++i)
        {
            const int64_t s = (int64_t) std::floor (ppq / step);
            const int si = (int) (((s % 16) + 16) % 16);
            const float a = sm.next();
            const float target = 1.f - a * (1.f - p.pattern[(size_t) si]);
            gain += (target - gain) * coef;
            for (int ch = 0; ch < nc; ++ch)
                b.getWritePointer (ch)[i] *= gain;
            ppq += perSample;
        }
        freePpq = ppq;
    }

private:
    Sm sm;
    float gain = 1.f, coef = 0.01f;
    double freePpq = 0.0;
};

// ---------------------------------------------------------------------------
// DELAY (tempo-synced, cross-feedback "ping-pong", tape-style time glides)
// ---------------------------------------------------------------------------
class DelayFx : public Effect
{
public:
    void prepare (double sr, int) override
    {
        for (auto& d : dl)
            d.prep ((int) (sr * 3.0));
        sm.prep (sr);
        smTime.prep (sr, 0.12);
    }

    void process (juce::AudioBuffer<float>& b, const Ctx& c, const P& p) override
    {
        static const float beats[5] = { 0.1875f, 0.25f, 0.375f, 0.5f, 0.75f };
        const int idx = juce::jmin (4, (int) (p.v[FX_DL][1] * 5.f));
        const float target = juce::jlimit (32.f, (float) (c.sr * 2.5), beats[idx] * (float) (60.0 / c.bpm * c.sr));
        const float fb = p.v[FX_DL][2] * 0.85f;

        sm.set (p.v[FX_DL][0]);
        smTime.set (target);
        const int nc = juce::jmin (2, b.getNumChannels());
        const int n = b.getNumSamples();

        for (int i = 0; i < n; ++i)
        {
            const float a = sm.next();
            const float d = smTime.next();
            float y[2] = { 0.f, 0.f };
            for (int ch = 0; ch < nc; ++ch)
                y[ch] = dl[ch].read (d);
            for (int ch = 0; ch < nc; ++ch)
            {
                float* data = b.getWritePointer (ch);
                const float x = data[i];
                const float other = (nc == 2) ? y[1 - ch] : y[0];
                dl[ch].push (x + fb * other);
                data[i] = x + a * y[ch];
            }
        }
    }

private:
    Dl dl[2];
    Sm sm, smTime;
};

// ===========================================================================
// TUNEZ: NEW EFFECTS
// ===========================================================================
struct Rng
{
    uint32_t s = 2463534242u;
    float next()
    {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return (float) (s & 0xFFFFFF) / 16777216.f;
    }
    int nextInt (int n) { return juce::jlimit (0, juce::jmax (0, n - 1), (int) (next() * (float) n)); }
};

// Position in beats: from the host when playing, otherwise a free-running clock
struct StepClock
{
    double freePpq = 0.0;
    double begin (const Ctx& c) const { return (c.hasPpq && c.playing) ? c.ppq : freePpq; }
    void end (double ppq) { freePpq = ppq; }
};

static inline float rdLin (const std::vector<float>& b, int mask, double pos)
{
    const double fl = std::floor (pos);
    const float fr = (float) (pos - fl);
    const int64_t i0 = (int64_t) fl;
    const float a = b[(size_t) (i0 & mask)];
    const float c = b[(size_t) ((i0 + 1) & mask)];
    return a + (c - a) * fr;
}

// ---------------------------------------------------------------------------
// GRANULAR: a cloud of overlapping grains with scatter, reverse grains and pitch
// ---------------------------------------------------------------------------
class GranularFx : public Effect
{
public:
    void prepare (double sr, int) override
    {
        size = 1;
        while ((double) size < sr * 4.0)
            size <<= 1;
        mask = size - 1;
        for (auto& b : buf)
            b.assign ((size_t) size, 0.f);
        wr = 0;
        counter = 0;
        for (auto& g : grains)
            g = {};
        sm.prep (sr);
        rng.s = 987654321u;
    }

    void process (juce::AudioBuffer<float>& b, const Ctx& c, const P& p) override
    {
        const float* v = p.v[FX_GRN];
        const int len = juce::jmax (256, (int) (c.sr * (0.015 + 0.22 * v[1])));
        const int interval = juce::jmax (1, len / 4);
        const float scat = v[2];
        const float semis = std::round ((v[3] - 0.5f) * 48.f);
        const double rate = std::pow (2.0, (double) semis / 12.0);

        sm.set (v[0]);
        const int nc = juce::jmin (2, b.getNumChannels());
        const int n = b.getNumSamples();

        for (int i = 0; i < n; ++i)
        {
            for (int ch = 0; ch < nc; ++ch)
                buf[ch][(size_t) (wr & mask)] = b.getReadPointer (ch)[i];
            ++wr;

            if (++counter >= interval)
            {
                counter = 0;
                for (auto& g : grains)
                    if (! g.on)
                    {
                        const bool rev = scat > 0.55f && rng.next() < 0.35f * scat;
                        const double base = (double) len * juce::jmax (1.0, rate) + 32.0;
                        double lag = base + (double) scat * c.sr * 1.2 * (double) rng.next();
                        lag = juce::jmin (lag, (double) size * 0.9);
                        g.on = true;
                        g.age = 0;
                        g.len = len;
                        if (rev)
                        {
                            g.pos = (double) wr - lag + (double) len * rate;
                            g.inc = -rate;
                        }
                        else
                        {
                            g.pos = (double) wr - lag;
                            g.inc = rate;
                        }
                        break;
                    }
            }

            float o[2] = { 0.f, 0.f };
            for (auto& g : grains)
            {
                if (! g.on)
                    continue;
                const float w = 0.5f - 0.5f * std::cos (kTwoPi * (float) g.age / (float) g.len);
                for (int ch = 0; ch < nc; ++ch)
                    o[ch] += rdLin (buf[ch], mask, g.pos) * w;
                g.pos += g.inc;
                if (++g.age >= g.len)
                    g.on = false;
            }

            const float a = sm.next();
            for (int ch = 0; ch < nc; ++ch)
            {
                float* d = b.getWritePointer (ch);
                d[i] = d[i] * (1.f - a) + o[ch] * 0.5f * a;
            }
        }
    }

private:
    struct Grain
    {
        double pos = 0, inc = 1;
        int age = 0, len = 1;
        bool on = false;
    };
    std::vector<float> buf[2];
    int size = 1, mask = 0, counter = 0;
    int64_t wr = 0;
    Grain grains[12];
    Rng rng;
    Sm sm;
};

// ---------------------------------------------------------------------------
// PITCH: dual-tap crossfading pitch shifter, -12..+12 semitones in whole steps
// ---------------------------------------------------------------------------
class PitchFx : public Effect
{
public:
    void prepare (double sr, int) override
    {
        for (auto& d : dl)
            d.prep ((int) (sr * 0.25));
        sm.prep (sr);
        ph = 0.f;
    }

    void process (juce::AudioBuffer<float>& b, const Ctx& c, const P& p) override
    {
        const float* v = p.v[FX_PIT];
        const float semis = std::round ((v[1] - 0.5f) * 24.f);
        const float ratio = std::pow (2.f, semis / 12.f);
        const float win = (0.03f + 0.07f * v[2]) * (float) c.sr;
        const float dph = (1.f - ratio) / win;

        sm.set (v[0]);
        const int nc = juce::jmin (2, b.getNumChannels());
        const int n = b.getNumSamples();

        for (int i = 0; i < n; ++i)
        {
            const float a = sm.next();
            float ph2 = ph + 0.5f;
            if (ph2 >= 1.f)
                ph2 -= 1.f;
            const float g1 = 0.5f - 0.5f * std::cos (kTwoPi * ph);
            const float g2 = 0.5f - 0.5f * std::cos (kTwoPi * ph2);
            for (int ch = 0; ch < nc; ++ch)
            {
                float* d = b.getWritePointer (ch);
                const float x = d[i];
                const float y = dl[ch].read (1.f + ph * win) * g1 + dl[ch].read (1.f + ph2 * win) * g2;
                dl[ch].push (x);
                d[i] = x * (1.f - a) + y * a;
            }
            ph += dph;
            if (ph >= 1.f)
                ph -= 1.f;
            if (ph < 0.f)
                ph += 1.f;
        }
    }

private:
    Dl dl[2];
    Sm sm;
    float ph = 0.f;
};

// ---------------------------------------------------------------------------
// STUTTER: on random half-beat steps, freezes a tiny loop and repeats it
// ---------------------------------------------------------------------------
class StutterFx : public Effect
{
public:
    void prepare (double sr, int) override
    {
        size = 1;
        while ((double) size < sr * 4.0)
            size <<= 1;
        mask = size - 1;
        for (int c = 0; c < 2; ++c)
        {
            buf[c].assign ((size_t) size, 0.f);
            loop[c].assign ((size_t) size, 0.f);
        }
        wr = 0;
        capLen = 64;
        lp = 0;
        active = false;
        gate = 0.f;
        lastStep = -1000000;
        clock = {};
        sm.prep (sr);
        coef = 1.f - std::exp (-1.f / (0.004f * (float) sr));
        rng.s = 13579u;
    }

    void process (juce::AudioBuffer<float>& b, const Ctx& c, const P& p) override
    {
        const float* v = p.v[FX_STU];
        static const double div[4] = { 0.25, 0.125, 0.0625, 0.03125 };
        const double loopBeats = div[juce::jmin (3, (int) (v[1] * 4.f))];
        const int loopLen = juce::jlimit (64, size - 8, (int) (loopBeats * 60.0 / c.bpm * c.sr));
        const double stepBeats = 0.5;
        const float chance = 0.05f + 0.9f * v[2];
        const double perSample = c.bpm / 60.0 / c.sr;

        sm.set (v[0]);
        double ppq = clock.begin (c);
        const int nc = juce::jmin (2, b.getNumChannels());
        const int n = b.getNumSamples();

        for (int i = 0; i < n; ++i)
        {
            for (int ch = 0; ch < nc; ++ch)
                buf[ch][(size_t) (wr & mask)] = b.getReadPointer (ch)[i];
            ++wr;

            const int64_t step = (int64_t) std::floor (ppq / stepBeats);
            if (step != lastStep)
            {
                lastStep = step;
                if (rng.next() < chance)
                {
                    capLen = loopLen;
                    for (int ch = 0; ch < nc; ++ch)
                        for (int k = 0; k < capLen; ++k)
                            loop[ch][(size_t) k] = buf[ch][(size_t) ((wr - capLen + k) & mask)];
                    lp = 0;
                    active = true;
                }
                else
                    active = false;
            }

            gate += ((active ? 1.f : 0.f) - gate) * coef;
            const float a = sm.next();
            const float edge = juce::jmin (1.f, (float) juce::jmin (lp, capLen - 1 - lp) / 32.f);
            for (int ch = 0; ch < nc; ++ch)
            {
                float* d = b.getWritePointer (ch);
                const float x = d[i];
                const float y = loop[ch][(size_t) lp] * edge;
                d[i] = x + (y - x) * gate * a;
            }
            if (++lp >= capLen)
                lp = 0;
            ppq += perSample;
        }
        clock.end (ppq);
    }

private:
    std::vector<float> buf[2], loop[2];
    int size = 1, mask = 0, capLen = 64, lp = 0;
    int64_t wr = 0, lastStep = 0;
    bool active = false;
    float gate = 0.f, coef = 0.01f;
    StepClock clock;
    Rng rng;
    Sm sm;
};

// ---------------------------------------------------------------------------
// TAPE STOP: the sound slows to a halt, then spins back up to speed
// ---------------------------------------------------------------------------
class TapeStopFx : public Effect
{
public:
    void prepare (double sr, int) override
    {
        size = 1;
        while ((double) size < sr * 4.0)
            size <<= 1;
        mask = size - 1;
        for (auto& b : buf)
            b.assign ((size_t) size, 0.f);
        wr = 0;
        state = 0;
        lastStep = -1000000;
        clock = {};
        sm.prep (sr);
        rng.s = 24680u;
    }

    void process (juce::AudioBuffer<float>& b, const Ctx& c, const P& p) override
    {
        const float* v = p.v[FX_TST];
        const int stopSamples = juce::jmax (256, (int) (c.sr * (0.12 + 1.0 * (double) v[1])));
        const int holdSamples = (int) (c.sr * 0.12);
        const int restartSamples = juce::jmax (128, stopSamples / 2);
        const int xfSamples = 2048;
        const float chance = 0.1f + 0.7f * v[2];
        const double stepBeats = 2.0;
        const double perSample = c.bpm / 60.0 / c.sr;

        sm.set (v[0]);
        double ppq = clock.begin (c);
        const int nc = juce::jmin (2, b.getNumChannels());
        const int n = b.getNumSamples();

        for (int i = 0; i < n; ++i)
        {
            float x[2] = { 0.f, 0.f };
            for (int ch = 0; ch < nc; ++ch)
            {
                x[ch] = b.getReadPointer (ch)[i];
                buf[ch][(size_t) (wr & mask)] = x[ch];
            }
            ++wr;

            const int64_t step = (int64_t) std::floor (ppq / stepBeats);
            if (step != lastStep)
            {
                lastStep = step;
                if (state == 0 && rng.next() < chance)
                {
                    state = 1;
                    counter = 0;
                    speed = 1.f;
                    readPos = (double) wr - 1.0;
                }
            }

            const float a = sm.next();
            if (state != 0)
            {
                float vol = 1.f, xf = 0.f;
                ++counter;
                if (state == 1)
                {
                    speed = std::pow (juce::jmax (0.f, 1.f - (float) counter / (float) stopSamples), 1.6f);
                    vol = std::sqrt (speed);
                    if (counter >= stopSamples)
                    {
                        state = 2;
                        counter = 0;
                    }
                }
                else if (state == 2)
                {
                    speed = 0.f;
                    vol = 0.f;
                    if (counter >= holdSamples)
                    {
                        state = 3;
                        counter = 0;
                    }
                }
                else if (state == 3)
                {
                    speed = juce::jmin (1.f, (float) counter / (float) restartSamples);
                    vol = std::sqrt (speed);
                    if (speed >= 1.f)
                    {
                        state = 4;
                        counter = 0;
                    }
                }
                else
                {
                    speed = 1.f;
                    xf = juce::jmin (1.f, (float) counter / (float) xfSamples);
                    if (counter >= xfSamples)
                        state = 0;
                }

                readPos += (double) speed;
                if (readPos > (double) wr - 2.0)
                    readPos = (double) wr - 2.0;

                for (int ch = 0; ch < nc; ++ch)
                {
                    const float y = rdLin (buf[ch], mask, readPos) * vol;
                    const float tape = y * (1.f - xf) + x[ch] * xf;
                    b.getWritePointer (ch)[i] = x[ch] + (tape - x[ch]) * a;
                }
            }
            ppq += perSample;
        }
        clock.end (ppq);
    }

private:
    std::vector<float> buf[2];
    int size = 1, mask = 0, state = 0, counter = 0;
    int64_t wr = 0, lastStep = 0;
    double readPos = 0.0;
    float speed = 1.f;
    StepClock clock;
    Rng rng;
    Sm sm;
};

// ---------------------------------------------------------------------------
// SCRAMBLE: re-plays slices of the recent past in random order, sometimes reversed
// ---------------------------------------------------------------------------
class ScrambleFx : public Effect
{
public:
    void prepare (double sr, int) override
    {
        size = 1;
        while ((double) size < sr * 10.0)
            size <<= 1;
        mask = size - 1;
        for (auto& b : buf)
            b.assign ((size_t) size, 0.f);
        wr = 0;
        pos = 0;
        lastStep = -1000000;
        clock = {};
        sm.prep (sr);
        rng.s = 112233u;
    }

    void process (juce::AudioBuffer<float>& b, const Ctx& c, const P& p) override
    {
        const float* v = p.v[FX_SCR];
        static const double div[4] = { 0.125, 0.25, 0.5, 1.0 };
        const double stepBeats = div[juce::jmin (3, (int) (v[1] * 4.f))];
        const int stepLen = juce::jmax (256, (int) (stepBeats * 60.0 / c.bpm * c.sr));
        const float chaos = v[2];
        const double perSample = c.bpm / 60.0 / c.sr;

        sm.set (v[0]);
        double ppq = clock.begin (c);
        const int nc = juce::jmin (2, b.getNumChannels());
        const int n = b.getNumSamples();

        for (int i = 0; i < n; ++i)
        {
            float x[2] = { 0.f, 0.f };
            for (int ch = 0; ch < nc; ++ch)
            {
                x[ch] = b.getReadPointer (ch)[i];
                buf[ch][(size_t) (wr & mask)] = x[ch];
            }
            ++wr;

            const int64_t step = (int64_t) std::floor (ppq / stepBeats);
            if (step != lastStep)
            {
                lastStep = step;
                pos = 0;
                curLen = stepLen;
                const int kMax = juce::jlimit (1, 8, (size - 16) / stepLen - 1);
                const int kRange = 1 + (int) std::round (chaos * (float) (kMax - 1));
                const int k = 1 + rng.nextInt (kRange);
                reverse = rng.next() < chaos * 0.45f;
                base = wr - (int64_t) k * curLen;
            }

            const int64_t idx = reverse ? (base + curLen - 1 - pos) : (base + pos);
            const float edge = juce::jmin (1.f, (float) juce::jmin (pos, curLen - 1 - pos) / 96.f);
            const float a = sm.next();
            for (int ch = 0; ch < nc; ++ch)
            {
                const float y = buf[ch][(size_t) (idx & mask)];
                const float w = y * edge + x[ch] * (1.f - edge);
                b.getWritePointer (ch)[i] = x[ch] + (w - x[ch]) * a;
            }
            if (pos < curLen - 1)
                ++pos;
            ppq += perSample;
        }
        clock.end (ppq);
    }

private:
    std::vector<float> buf[2];
    int size = 1, mask = 0, pos = 0, curLen = 256;
    int64_t wr = 0, lastStep = 0, base = 0;
    bool reverse = false;
    StepClock clock;
    Rng rng;
    Sm sm;
};

// ---------------------------------------------------------------------------
// REV VERB: a reverb tail recorded and played backwards (swells into the next beat)
// ---------------------------------------------------------------------------
class RevVerbFx : public Effect
{
public:
    void prepare (double sr, int maxBlock) override
    {
        cap = (int) (sr * 10.0);
        for (int c = 0; c < 2; ++c)
        {
            rec[c].assign ((size_t) cap, 0.f);
            play[c].assign ((size_t) cap, 0.f);
        }
        len = 0;
        pos = 0;
        playLen = 0;
        reverb.setSampleRate (sr);
        reverb.reset();
        tmp.setSize (2, juce::jmax (1, maxBlock));
        sm.prep (sr);
    }

    void process (juce::AudioBuffer<float>& b, const Ctx& c, const P& p) override
    {
        const float* v = p.v[FX_RVB];
        static const float beats[4] = { 0.5f, 1.f, 2.f, 4.f };
        const int idx = juce::jmin (3, (int) (v[1] * 4.f));
        const int target = juce::jlimit (512, cap, (int) (beats[idx] * 60.0 / c.bpm * c.sr));
        if (len == 0)
            len = target;

        const int n = b.getNumSamples();
        const int nc = juce::jmin (2, b.getNumChannels());
        tmp.setSize (2, n, false, false, true);
        for (int ch = 0; ch < 2; ++ch)
            tmp.copyFrom (ch, 0, b, juce::jmin (ch, nc - 1), 0, n);

        juce::Reverb::Parameters rp;
        rp.roomSize = 0.6f + 0.39f * v[2];
        rp.damping = 0.4f;
        rp.wetLevel = 1.f;
        rp.dryLevel = 0.f;
        rp.width = 1.f;
        rp.freezeMode = 0.f;
        reverb.setParameters (rp);
        reverb.processStereo (tmp.getWritePointer (0), tmp.getWritePointer (1), n);

        sm.set (v[0]);
        for (int i = 0; i < n; ++i)
        {
            const float a = sm.next() * 0.9f;
            for (int ch = 0; ch < nc; ++ch)
            {
                rec[ch][(size_t) pos] = tmp.getReadPointer (ch)[i];
                float w = 0.f;
                if (playLen > 0 && pos < playLen)
                {
                    const int pi = playLen - 1 - pos;
                    const float fade = juce::jmin (1.f, juce::jmin ((float) (pos + 1) / 128.f, (float) (pi + 1) / 128.f));
                    w = play[ch][(size_t) pi] * fade;
                }
                b.getWritePointer (ch)[i] += w * a;
            }
            if (++pos >= len)
            {
                pos = 0;
                for (int ch = 0; ch < 2; ++ch)
                    std::swap (rec[ch], play[ch]);
                playLen = len;
                len = target;
            }
        }
    }

private:
    juce::Reverb reverb;
    juce::AudioBuffer<float> tmp;
    std::vector<float> rec[2], play[2];
    int cap = 1, len = 0, pos = 0, playLen = 0;
    Sm sm;
};

// ---------------------------------------------------------------------------
// PHASER (juce::dsp::Phaser)
// ---------------------------------------------------------------------------
class PhaserFx : public Effect
{
public:
    void prepare (double sr, int maxBlock) override
    {
        maxB = juce::jmax (1, maxBlock);
        juce::dsp::ProcessSpec spec { sr, (juce::uint32) maxB, 2 };
        ph.prepare (spec);
        ph.reset();
        tmp.setSize (2, maxB);
        sm.prep (sr);
    }

    void process (juce::AudioBuffer<float>& b, const Ctx&, const P& p) override
    {
        const float* v = p.v[FX_PHA];
        ph.setRate (0.05f + v[1] * v[1] * 6.f);
        ph.setDepth (0.35f + 0.65f * v[2]);
        ph.setCentreFrequency (300.f + 1200.f * v[2]);
        ph.setFeedback ((v[3] - 0.5f) * 1.7f);
        ph.setMix (1.f);

        sm.set (v[0]);
        const int nc = juce::jmin (2, b.getNumChannels());
        const int n = b.getNumSamples();

        for (int start = 0; start < n; start += maxB)
        {
            const int len = juce::jmin (maxB, n - start);
            for (int ch = 0; ch < 2; ++ch)
                tmp.copyFrom (ch, 0, b, juce::jmin (ch, nc - 1), start, len);
            juce::dsp::AudioBlock<float> blk (tmp);
            auto sub = blk.getSubBlock (0, (size_t) len);
            ph.process (juce::dsp::ProcessContextReplacing<float> (sub));
            for (int i = 0; i < len; ++i)
            {
                const float a = sm.next() * 0.5f;
                for (int ch = 0; ch < nc; ++ch)
                {
                    float* d = b.getWritePointer (ch) + start;
                    d[i] = d[i] * (1.f - a) + tmp.getReadPointer (ch)[i] * a;
                }
            }
        }
    }

private:
    juce::dsp::Phaser<float> ph;
    juce::AudioBuffer<float> tmp;
    int maxB = 512;
    Sm sm;
};

// ---------------------------------------------------------------------------
// WOBBLE: tape wow & flutter (pitch wobble)
// ---------------------------------------------------------------------------
class WobbleFx : public Effect
{
public:
    void prepare (double sr, int) override
    {
        for (auto& d : dl)
            d.prep ((int) (sr * 0.05));
        sm.prep (sr);
        phase = 0.f;
    }

    void process (juce::AudioBuffer<float>& b, const Ctx& c, const P& p) override
    {
        const float* v = p.v[FX_WOB];
        const float rate = 0.2f * std::pow (40.f, v[1]);
        const float depth = v[2] * 0.010f * (float) c.sr;
        const float base = 0.014f * (float) c.sr;
        const float inc = rate / (float) c.sr;

        sm.set (v[0]);
        const int nc = juce::jmin (2, b.getNumChannels());
        const int n = b.getNumSamples();

        for (int i = 0; i < n; ++i)
        {
            const float a = sm.next();
            const float lfo = std::sin (kTwoPi * phase) + 0.3f * std::sin (kTwoPi * phase * 2.7f + 1.f);
            const float del = base + depth * lfo * 0.77f;
            for (int ch = 0; ch < nc; ++ch)
            {
                float* d = b.getWritePointer (ch);
                const float x = d[i];
                const float y = dl[ch].read (del);
                dl[ch].push (x);
                d[i] = x * (1.f - a) + y * a;
            }
            phase += inc;
            if (phase >= 1.f)
                phase -= 1.f;
        }
    }

private:
    Dl dl[2];
    Sm sm;
    float phase = 0.f;
};

// ---------------------------------------------------------------------------
// RING MOD
// ---------------------------------------------------------------------------
class RingFx : public Effect
{
public:
    void prepare (double sr, int) override
    {
        sm.prep (sr);
        phase = 0.f;
    }

    void process (juce::AudioBuffer<float>& b, const Ctx& c, const P& p) override
    {
        const float* v = p.v[FX_RNG];
        const float freq = 20.f * std::pow (100.f, v[1]);
        const float inc = freq / (float) c.sr;

        sm.set (v[0]);
        const int nc = juce::jmin (2, b.getNumChannels());
        const int n = b.getNumSamples();

        for (int i = 0; i < n; ++i)
        {
            const float a = sm.next();
            const float car = std::sin (kTwoPi * phase);
            for (int ch = 0; ch < nc; ++ch)
            {
                float* d = b.getWritePointer (ch);
                d[i] = d[i] * (1.f - a) + d[i] * car * a;
            }
            phase += inc;
            if (phase >= 1.f)
                phase -= 1.f;
        }
    }

private:
    Sm sm;
    float phase = 0.f;
};

// ---------------------------------------------------------------------------
// DRIVE (soft saturation + tone)
// ---------------------------------------------------------------------------
class DriveFx : public Effect
{
public:
    void prepare (double sr, int) override
    {
        sm.prep (sr);
        z[0] = z[1] = 0.f;
    }

    void process (juce::AudioBuffer<float>& b, const Ctx& c, const P& p) override
    {
        const float* v = p.v[FX_DRV];
        const float pre = 1.f + v[1] * 40.f;
        const float makeup = 0.9f / (0.6f + 0.4f * std::sqrt (pre));
        const float fc = juce::jmin (0.45f * (float) c.sr, 500.f * std::pow (32.f, v[2]));
        const float g = 1.f - std::exp (-kTwoPi * fc / (float) c.sr);

        sm.set (v[0]);
        const int nc = juce::jmin (2, b.getNumChannels());
        const int n = b.getNumSamples();

        for (int i = 0; i < n; ++i)
        {
            const float a = sm.next();
            for (int ch = 0; ch < nc; ++ch)
            {
                float* d = b.getWritePointer (ch);
                const float x = d[i];
                const float y = std::tanh (x * pre) * makeup;
                z[ch] += g * (y - z[ch]);
                d[i] = x + (z[ch] - x) * a;
            }
        }
    }

private:
    Sm sm;
    float z[2] {};
};

// ---------------------------------------------------------------------------
// RESONATOR: tuned comb filter; pitch snaps to semitones so it sings in tune
// ---------------------------------------------------------------------------
class ResonatorFx : public Effect
{
public:
    void prepare (double sr, int) override
    {
        for (auto& d : dl)
            d.prep ((int) (sr / 40.0) + 8);
        sm.prep (sr);
        smD.prep (sr, 0.05);
        lp[0] = lp[1] = 0.f;
    }

    void process (juce::AudioBuffer<float>& b, const Ctx& c, const P& p) override
    {
        const float* v = p.v[FX_RES];
        const int midi = 36 + (int) std::floor (juce::jmin (0.999f, v[1]) * 48.f);
        const float f = 440.f * std::pow (2.f, ((float) midi - 69.f) / 12.f);
        const float fb = 0.55f + 0.4f * v[2];
        const float wetGain = (1.f - fb) * 2.5f;

        sm.set (v[0]);
        smD.set (juce::jmax (2.f, (float) c.sr / f));
        const int nc = juce::jmin (2, b.getNumChannels());
        const int n = b.getNumSamples();

        for (int i = 0; i < n; ++i)
        {
            const float a = sm.next();
            const float d = smD.next();
            for (int ch = 0; ch < nc; ++ch)
            {
                float* data = b.getWritePointer (ch);
                const float x = data[i];
                const float yd = dl[ch].read (d);
                lp[ch] += 0.45f * (yd - lp[ch]);
                dl[ch].push (x + fb * lp[ch]);
                data[i] = x + a * std::tanh (lp[ch] * wetGain);
            }
        }
    }

private:
    Dl dl[2];
    Sm sm, smD;
    float lp[2] {};
};

// ---------------------------------------------------------------------------
// AUTOPAN / TREMOLO
// ---------------------------------------------------------------------------
class AutopanFx : public Effect
{
public:
    void prepare (double sr, int) override
    {
        sm.prep (sr);
        phase = 0.f;
    }

    void process (juce::AudioBuffer<float>& b, const Ctx& c, const P& p) override
    {
        const float* v = p.v[FX_APN];
        const float rate = 0.1f * std::pow (160.f, v[1]);
        const float inc = rate / (float) c.sr;
        const float m = v[2];

        sm.set (v[0]);
        const int nc = juce::jmin (2, b.getNumChannels());
        const int n = b.getNumSamples();

        for (int i = 0; i < n; ++i)
        {
            const float a = sm.next();
            const float lfo = std::sin (kTwoPi * phase);
            const float panD = a * (1.f - m);
            const float tremD = a * m;
            const float pp = 0.5f + 0.5f * panD * lfo;
            const float gL = std::cos (pp * juce::MathConstants<float>::halfPi) * 1.4142f;
            const float gR = std::sin (pp * juce::MathConstants<float>::halfPi) * 1.4142f;
            const float trem = 1.f - tremD * (0.5f + 0.5f * lfo);
            if (nc == 2)
            {
                b.getWritePointer (0)[i] *= gL * trem;
                b.getWritePointer (1)[i] *= gR * trem;
            }
            else if (nc == 1)
                b.getWritePointer (0)[i] *= trem;
            phase += inc;
            if (phase >= 1.f)
                phase -= 1.f;
        }
    }

private:
    Sm sm;
    float phase = 0.f;
};
