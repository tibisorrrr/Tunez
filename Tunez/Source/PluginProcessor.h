#pragma once
#include "Common.h"
#include "FX.h"
#include "Params.h"

class TunezProcessor : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    TunezProcessor();
    ~TunezProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Tunez"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 6.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // UI actions (message thread)
    void requestRandomize() { triggerAsyncUpdate(); }
    void requestBack();
    bool canGoBack() const { return ! history.empty(); }

    juce::AudioProcessorValueTreeState apvts;
    std::array<std::atomic<float>, 16> pattern;
    std::array<std::atomic<int>, NUM_FX> order;

    // Read by the editor for animation
    std::atomic<float> outLevel { 0.f };
    std::atomic<int> randomizeCount { 0 };
    std::atomic<int> recipeIndex { -1 };

private:
    struct Snapshot
    {
        juce::ValueTree state;
        std::array<float, 16> pat;
        std::array<int, NUM_FX> ord;
    };

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void handleAsyncUpdate() override;
    void randomizeNow();
    void pushHistory();
    float get (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }
    void setParam (const juce::String& id, float value01);
    juce::String patternToString() const;
    juce::String orderToString() const;
    void loadPatternAndOrder (const juce::ValueTree& s);

    std::array<std::unique_ptr<Effect>, NUM_FX> fx;
    std::array<std::array<std::atomic<float>*, MAX_PARAMS>, NUM_FX> prm {};
    std::array<int, NUM_FX> tailLeft {};
    std::atomic<float>* mixPtr = nullptr;
    std::atomic<float>* intensityPtr = nullptr;
    juce::AudioBuffer<float> dryBuf;
    juce::SmoothedValue<float> mixSm;
    juce::Random rng;
    std::vector<Snapshot> history;
    bool lastRandomizeParam = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TunezProcessor)
};
