#include "PluginProcessor.h"
#include "PluginEditor.h"

// ---------------------------------------------------------------------------
juce::AudioProcessorValueTreeState::ParameterLayout TunezProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto pct = [] (float v, int) { return String (juce::roundToInt (v * 100.f)) + "%"; };
    auto attrs = [&]() { return AudioParameterFloatAttributes().withStringFromValueFunction (pct); };

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 }, "Mix", NormalisableRange<float> (0.f, 1.f), 1.f, attrs()));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "intensity", 1 }, "Power", NormalisableRange<float> (0.f, 1.f), 1.f, attrs()));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "density", 1 }, "Density", NormalisableRange<float> (0.f, 1.f), 0.5f, attrs()));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "chaos", 1 }, "Chaos", NormalisableRange<float> (0.f, 1.f), 0.6f, attrs()));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "shuffle_order", 1 }, "Shuffle Order", true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "randomize", 1 }, "Randomize", false));

    for (const auto& e : effectDefs())
    {
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { e.lockId, 1 }, e.name + " Lock", false));
        for (size_t k = 0; k < e.params.size(); ++k)
        {
            const auto& pd = e.params[k];
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { pd.id, 1 }, e.name + " " + pd.label,
                                                               NormalisableRange<float> (0.f, 1.f), k == 0 ? 0.f : 0.5f, attrs()));
        }
    }
    return layout;
}

// ---------------------------------------------------------------------------
TunezProcessor::TunezProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    for (auto& p : pattern)
        p.store (1.f);

    const int defaultOrder[NUM_FX] = { FX_DRV, FX_FLT, FX_CR, FX_RNG, FX_RES, FX_PIT, FX_GRN, FX_STR, FX_SCR, FX_STU, FX_TST,
                                       FX_REV, FX_WOB, FX_PHA, FX_FL, FX_FG, FX_APN, FX_GT, FX_DL, FX_VERB, FX_RVB };
    for (int i = 0; i < NUM_FX; ++i)
        order[(size_t) i].store (defaultOrder[i]);

    fx[FX_REV] = std::make_unique<ReverseFx>();
    fx[FX_VERB] = std::make_unique<ReverbFx>();
    fx[FX_STR] = std::make_unique<StretchFx>();
    fx[FX_FL] = std::make_unique<FlangerFx>();
    fx[FX_FG] = std::make_unique<FlangusFx>();
    fx[FX_FLT] = std::make_unique<FilterFx>();
    fx[FX_CR] = std::make_unique<CrushFx>();
    fx[FX_GT] = std::make_unique<GateFx>();
    fx[FX_DL] = std::make_unique<DelayFx>();
    fx[FX_GRN] = std::make_unique<GranularFx>();
    fx[FX_PIT] = std::make_unique<PitchFx>();
    fx[FX_STU] = std::make_unique<StutterFx>();
    fx[FX_TST] = std::make_unique<TapeStopFx>();
    fx[FX_SCR] = std::make_unique<ScrambleFx>();
    fx[FX_RVB] = std::make_unique<RevVerbFx>();
    fx[FX_PHA] = std::make_unique<PhaserFx>();
    fx[FX_WOB] = std::make_unique<WobbleFx>();
    fx[FX_RNG] = std::make_unique<RingFx>();
    fx[FX_DRV] = std::make_unique<DriveFx>();
    fx[FX_RES] = std::make_unique<ResonatorFx>();
    fx[FX_APN] = std::make_unique<AutopanFx>();

    const auto& defs = effectDefs();
    for (size_t e = 0; e < defs.size(); ++e)
        for (size_t k = 0; k < defs[e].params.size(); ++k)
            prm[e][k] = apvts.getRawParameterValue (defs[e].params[k].id);
    mixPtr = apvts.getRawParameterValue ("mix");
    intensityPtr = apvts.getRawParameterValue ("intensity");

    rng.setSeedRandomly();
}

TunezProcessor::~TunezProcessor()
{
    cancelPendingUpdate();
}

bool TunezProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
           && l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void TunezProcessor::prepareToPlay (double sr, int block)
{
    for (auto& e : fx)
        e->prepare (sr, block);
    tailLeft.fill (0);
    dryBuf.setSize (2, juce::jmax (1, block));
    mixSm.reset (sr, 0.03);
    mixSm.setCurrentAndTargetValue (mixPtr->load());
    lastRandomizeParam = false;
}

// ---------------------------------------------------------------------------
void TunezProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int nc = juce::jmin (2, buffer.getNumChannels());

    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, n);

    // Automatable "Randomize" trigger (rising edge)
    const bool r = get ("randomize") > 0.5f;
    if (r && ! lastRandomizeParam)
        triggerAsyncUpdate();
    lastRandomizeParam = r;

    // Transport info
    Ctx c;
    c.sr = getSampleRate();
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto bpm = pos->getBpm())
                c.bpm = juce::jlimit (30.0, 400.0, *bpm);
            if (auto q = pos->getPpqPosition())
            {
                c.ppq = *q;
                c.hasPpq = true;
            }
            c.playing = pos->getIsPlaying();
        }
    }

    // Parameter snapshot
    P p;
    const auto& defs = effectDefs();
    const float inten = intensityPtr->load();
    for (size_t e = 0; e < defs.size(); ++e)
        for (size_t k = 0; k < defs[e].params.size(); ++k)
            p.v[e][k] = prm[e][k]->load();
    for (size_t e = 0; e < defs.size(); ++e)
        p.v[e][0] *= inten;
    for (size_t i = 0; i < 16; ++i)
        p.pattern[i] = pattern[i].load();

    // Keep dry copy for the global mix
    dryBuf.setSize (2, n, false, false, true);
    for (int ch = 0; ch < nc; ++ch)
        dryBuf.copyFrom (ch, 0, buffer, ch, 0, n);

    // Effect chain in the current (possibly shuffled) order. Effects that are off
    // are skipped once their tail has died away, which saves a lot of CPU.
    const int tailSamples = (int) (c.sr * 4.0);
    for (int i = 0; i < NUM_FX; ++i)
    {
        const int idx = juce::jlimit (0, NUM_FX - 1, order[(size_t) i].load());
        if (p.v[idx][0] > 0.002f)
            tailLeft[(size_t) idx] = tailSamples;
        else
            tailLeft[(size_t) idx] -= n;

        if (tailLeft[(size_t) idx] > 0)
            fx[(size_t) idx]->process (buffer, c, p);
    }

    // Global mix + safety
    mixSm.setTargetValue (mixPtr->load());
    float peak = 0.f;
    for (int i = 0; i < n; ++i)
    {
        const float m = mixSm.getNextValue();
        for (int ch = 0; ch < nc; ++ch)
        {
            float* d = buffer.getWritePointer (ch);
            const float dry = dryBuf.getReadPointer (ch)[i];
            float out = dry + (d[i] - dry) * m;
            if (! std::isfinite (out))
                out = 0.f;
            out = juce::jlimit (-8.f, 8.f, out);
            d[i] = out;
            peak = juce::jmax (peak, std::abs (out));
        }
    }
    const float lv = juce::jmin (1.f, peak * 1.5f);
    outLevel.store (juce::jmax (lv, outLevel.load() * 0.9f));
}

// ---------------------------------------------------------------------------
// Randomize
// ---------------------------------------------------------------------------
void TunezProcessor::setParam (const juce::String& id, float value01)
{
    if (auto* prmt = apvts.getParameter (id))
    {
        prmt->beginChangeGesture();
        prmt->setValueNotifyingHost (juce::jlimit (0.f, 1.f, value01));
        prmt->endChangeGesture();
    }
}

void TunezProcessor::pushHistory()
{
    Snapshot s;
    s.state = apvts.copyState();
    for (size_t i = 0; i < 16; ++i)
        s.pat[i] = pattern[i].load();
    for (size_t i = 0; i < NUM_FX; ++i)
        s.ord[i] = order[i].load();
    history.push_back (std::move (s));
    if (history.size() > 32)
        history.erase (history.begin());
}

void TunezProcessor::handleAsyncUpdate()
{
    randomizeNow();
}

void TunezProcessor::randomizeNow()
{
    pushHistory();

    const auto& defs = effectDefs();
    const float density = get ("density");
    const float chaos = get ("chaos");
    const float pOn = 0.04f + 0.26f * density;
    const float spread = 0.4f + 0.6f * chaos;

    // Half the time, build the sound around a curated recipe of effects
    std::array<bool, NUM_FX> forced {};
    int recipe = -1;
    if (rng.nextFloat() < 0.55f)
    {
        recipe = rng.nextInt ((int) recipes().size());
        for (int e : recipes()[(size_t) recipe].fx)
            forced[(size_t) e] = true;
    }
    recipeIndex.store (recipe);

    int active = 0;
    std::vector<int> unlocked;

    for (int e = 0; e < (int) defs.size(); ++e)
    {
        const auto& d = defs[(size_t) e];
        if (get (d.lockId) > 0.5f)
        {
            if (get (d.params[0].id) > 0.01f)
                ++active;
            continue;
        }
        unlocked.push_back (e);

        const bool on = forced[(size_t) e] || rng.nextFloat() < (recipe >= 0 ? pOn * 0.4f : pOn);
        if (on)
            ++active;
        for (size_t k = 0; k < d.params.size(); ++k)
        {
            float v;
            if (k == 0)
                v = on ? 0.4f + 0.6f * rng.nextFloat() : 0.f;
            else if (d.params[k].id.endsWith ("_chance"))
                v = 0.4f + 0.6f * rng.nextFloat();
            else
                v = 0.5f + (rng.nextFloat() - 0.5f) * spread;
            setParam (d.params[k].id, v);
        }
    }

    // Always leave at least two effects running
    for (int guard = 0; active < 2 && ! unlocked.empty() && guard < 40; ++guard)
    {
        const int e = unlocked[(size_t) rng.nextInt ((int) unlocked.size())];
        if (get (defs[(size_t) e].params[0].id) < 0.01f)
        {
            setParam (defs[(size_t) e].params[0].id, 0.5f + 0.5f * rng.nextFloat());
            ++active;
        }
    }

    // New gate pattern (unless gate is locked)
    if (get ("lock_gt") < 0.5f)
    {
        const float on = 0.35f + rng.nextFloat() * 0.5f;
        for (auto& s : pattern)
        {
            if (rng.nextFloat() < on)
                s.store (1.f);
            else
                s.store (rng.nextFloat() < 0.3f ? 0.3f : 0.f);
        }
        if (rng.nextFloat() < 0.6f)
            pattern[0].store (1.f);
    }

    // Shuffle the order of the effects in the chain
    if (get ("shuffle_order") > 0.5f)
    {
        std::array<int, NUM_FX> o;
        for (size_t i = 0; i < NUM_FX; ++i)
            o[i] = order[i].load();
        for (int i = NUM_FX - 1; i > 0; --i)
            std::swap (o[(size_t) i], o[(size_t) rng.nextInt (i + 1)]);
        for (size_t i = 0; i < NUM_FX; ++i)
            order[i].store (o[i]);
    }

    randomizeCount.fetch_add (1);
}

void TunezProcessor::requestBack()
{
    if (history.empty())
        return;
    auto s = std::move (history.back());
    history.pop_back();
    apvts.replaceState (s.state);
    for (size_t i = 0; i < 16; ++i)
        pattern[i].store (s.pat[i]);
    for (size_t i = 0; i < NUM_FX; ++i)
        order[i].store (s.ord[i]);
    recipeIndex.store (-1);
    randomizeCount.fetch_add (1);
}

// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------
juce::String TunezProcessor::patternToString() const
{
    juce::StringArray a;
    for (auto& p : pattern)
        a.add (juce::String (p.load(), 3));
    return a.joinIntoString (",");
}

juce::String TunezProcessor::orderToString() const
{
    juce::StringArray a;
    for (auto& o : order)
        a.add (juce::String (o.load()));
    return a.joinIntoString (",");
}

void TunezProcessor::loadPatternAndOrder (const juce::ValueTree& s)
{
    auto pa = juce::StringArray::fromTokens (s.getProperty ("pattern").toString(), ",", "");
    if (pa.size() == 16)
        for (int i = 0; i < 16; ++i)
            pattern[(size_t) i].store (pa[i].getFloatValue());

    auto oa = juce::StringArray::fromTokens (s.getProperty ("order").toString(), ",", "");
    if (oa.size() == NUM_FX)
    {
        std::array<bool, NUM_FX> seen {};
        std::array<int, NUM_FX> tmp {};
        bool ok = true;
        for (int i = 0; i < NUM_FX; ++i)
        {
            const int v = oa[i].getIntValue();
            if (v < 0 || v >= NUM_FX || seen[(size_t) v])
            {
                ok = false;
                break;
            }
            seen[(size_t) v] = true;
            tmp[(size_t) i] = v;
        }
        if (ok)
            for (size_t i = 0; i < NUM_FX; ++i)
                order[i].store (tmp[i]);
    }
}

void TunezProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("pattern", patternToString(), nullptr);
    state.setProperty ("order", orderToString(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void TunezProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
    {
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto vt = juce::ValueTree::fromXml (*xml);
            apvts.replaceState (vt);
            loadPatternAndOrder (vt);
        }
    }
}

juce::AudioProcessorEditor* TunezProcessor::createEditor()
{
    return new TunezEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new TunezProcessor();
}
