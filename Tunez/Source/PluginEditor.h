#pragma once
#include "PluginProcessor.h"

// Shared animation state, updated by the editor's timer and read by all the drawing code
struct Anim
{
    float t = 0.f;      // seconds
    float level = 0.f;  // smoothed output level 0..1
    float burst = 0.f;  // 1 right after randomize, decays to 0
};

// Chunky outlined "cartoon" look for knobs, toggles and buttons
class CartoonLnF : public juce::LookAndFeel_V4
{
public:
    CartoonLnF();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
};

// Big, bouncy button
class BigButton : public juce::Button, private juce::Timer
{
public:
    BigButton (const juce::String& text, juce::Colour c, float fontSize);
    void paintButton (juce::Graphics&, bool over, bool down) override;
    void bounce();

private:
    void clicked() override { bounce(); }
    void timerCallback() override;

    juce::Colour colour;
    float fontSize, squash = 0.f, tt = 0.f;
};

// A slider that is drawn as an original cartoon character holding a dial.
// type 0 = "Bonk" (fuzzy one-eyed blob), type 1 = "Squig" (spiral-eyed noodle)
class CharKnob : public juce::Slider
{
public:
    CharKnob (int type, const juce::String& label, juce::Colour dialColour, const Anim& a);
    void paint (juce::Graphics&) override;

private:
    void drawBonk (juce::Graphics&, float cx, float cy, float val, bool drag);
    void drawSquig (juce::Graphics&, float cx, float cy, float val, bool drag);
    void drawDial (juce::Graphics&, float cx, float cy, float radius, float prop);

    int type;
    juce::String label;
    juce::Colour dialColour;
    const Anim& anim;
};

// One card per effect: title strip (animated stripes when the effect is on), lock, knobs
class FxPanel : public juce::Component
{
public:
    FxPanel (juce::AudioProcessorValueTreeState& state, const EffectDef& def, int index, const Anim& a);
    void paint (juce::Graphics&) override;
    void resized() override;
    void tick();

private:
    juce::AudioProcessorValueTreeState& apvts;
    const EffectDef& def;
    const Anim& anim;
    juce::Colour colour;
    float lastAmt = -1.f;

    juce::ToggleButton lock { "LOCK" };
    std::vector<std::unique_ptr<juce::Slider>> sliders;
    // attachments must be destroyed before the components they point to
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> attachments;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> lockAttachment;
};

class TunezEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit TunezEditor (TunezProcessor&);
    ~TunezEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

private:
    struct Particle
    {
        float x, y, vx, vy, life, maxLife, size, rot, vr;
        juce::Colour col;
        int shape;
    };

    void timerCallback() override;
    void triggerBurst();

    TunezProcessor& proc;
    Anim anim;
    CartoonLnF lnf;

    BigButton randomBtn { "RANDOMIZE!", juce::Colour (0xffff3b30), 38.f };
    BigButton backBtn { "BACK", juce::Colour (0xff35c2ff), 18.f };
    juce::ToggleButton shuffleBtn { "SHUFFLE ORDER" };
    juce::Slider densitySlider, chaosSlider;
    CharKnob bonk { 0, "BONK  -  MIX", juce::Colour (0xff3df0c4), anim };
    CharKnob squig { 1, "SQUIG  -  POWER", juce::Colour (0xffff5a36), anim };

    std::vector<std::unique_ptr<FxPanel>> panels;

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> mixAtt, powerAtt, densityAtt, chaosAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> shuffleAtt;

    std::vector<Particle> particles;
    juce::Random rnd;
    juce::String burstText;
    float burstLife = 0.f, burstRot = 0.f, burstX = 0.f, burstY = 0.f;
    int lastRandCount = 0;
    int recipeShown = -2;

    static constexpr int headerH = 250;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TunezEditor)
};
