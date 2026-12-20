#include "PluginEditor.h"

namespace
{
using juce::Colour;
namespace Colours = juce::Colours;
using juce::Graphics;
using juce::Path;
using juce::PathStrokeType;
using juce::Point;
using juce::Rectangle;

constexpr float kPi = juce::MathConstants<float>::pi;
const Colour kInk = Colours::black;

juce::Font toon (float size)
{
    return juce::Font (juce::FontOptions ("Comic Sans MS", size, juce::Font::bold));
}

void drawToonText (Graphics& g, const juce::String& s, Rectangle<float> r, juce::Justification j, Colour fill, float outline = 2.f)
{
    g.setColour (kInk);
    for (int dx = -1; dx <= 1; ++dx)
        for (int dy = -1; dy <= 1; ++dy)
            if (dx != 0 || dy != 0)
                g.drawText (s, r.translated ((float) dx * outline, (float) dy * outline), j, false);
    g.setColour (fill);
    g.drawText (s, r, j, false);
}

void outlineFill (Graphics& g, const Path& p, Colour fill, float w = 4.f)
{
    g.setColour (fill);
    g.fillPath (p);
    g.setColour (kInk);
    g.strokePath (p, PathStrokeType (w, PathStrokeType::curved, PathStrokeType::rounded));
}

void outlineEllipse (Graphics& g, Rectangle<float> r, Colour fill, float w = 4.f)
{
    g.setColour (fill);
    g.fillEllipse (r);
    g.setColour (kInk);
    g.drawEllipse (r, w);
}

Path starPath (Point<float> c, int points, float inner, float outer, float rot = 0.f)
{
    Path p;
    p.addStar (c, points, inner, outer, rot);
    return p;
}
} // namespace

// ===========================================================================
// Look and feel
// ===========================================================================
CartoonLnF::CartoonLnF()
{
    setDefaultSansSerifTypefaceName ("Comic Sans MS");
}

void CartoonLnF::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s)
{
    auto b = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.f);
    const float r = juce::jmin (b.getWidth(), b.getHeight()) / 2.f;
    const auto c = b.getCentre();
    const auto disc = Rectangle<float> (r * 2.f, r * 2.f).withCentre (c);

    g.setColour (kInk);
    g.fillEllipse (disc.translated (2.f, 3.f));
    g.setColour (Colour (0xfffff3d6));
    g.fillEllipse (disc);

    const float ang = a0 + (a1 - a0) * pos;
    Path arc;
    arc.addCentredArc (c.x, c.y, r * 0.68f, r * 0.68f, 0.f, a0, ang, true);
    if (pos > 0.002f)
    {
        g.setColour (s.findColour (juce::Slider::rotarySliderFillColourId));
        g.strokePath (arc, PathStrokeType (r * 0.30f, PathStrokeType::curved, PathStrokeType::butt));
    }

    g.setColour (kInk);
    g.drawEllipse (disc, 2.5f);
    const Point<float> tip (c.x + r * 0.88f * std::sin (ang), c.y - r * 0.88f * std::cos (ang));
    g.drawLine (c.x, c.y, tip.x, tip.y, 3.f);
    g.fillEllipse (Rectangle<float> (6.f, 6.f).withCentre (c));
}

void CartoonLnF::drawToggleButton (Graphics& g, juce::ToggleButton& b, bool, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (2.f);
    const bool on = b.getToggleState();
    g.setColour (kInk);
    g.fillRoundedRectangle (r.translated (1.5f, 2.f), 7.f);
    g.setColour (on ? Colour (0xffffd23f) : Colour (0xff4a3a72));
    g.fillRoundedRectangle (r, 7.f);
    g.setColour (kInk);
    g.drawRoundedRectangle (r, 7.f, 2.f);
    g.setColour (on ? kInk : Colours::white.withAlpha (0.9f));
    g.setFont (toon (juce::jmin (13.f, r.getHeight() * 0.6f)));
    g.drawText (b.getButtonText(), r, juce::Justification::centred, false);
}

// ===========================================================================
// BigButton
// ===========================================================================
BigButton::BigButton (const juce::String& text, Colour c, float fs) : juce::Button (text), colour (c), fontSize (fs) {}

void BigButton::bounce()
{
    squash = 1.f;
    tt = 0.f;
    startTimerHz (60);
}

void BigButton::timerCallback()
{
    tt += 0.7f;
    squash *= 0.9f;
    if (squash < 0.01f)
    {
        squash = 0.f;
        stopTimer();
    }
    repaint();
}

void BigButton::paintButton (Graphics& g, bool over, bool down)
{
    const float wob = squash * std::sin (tt);
    const float sx = 1.f + 0.10f * wob - (down ? 0.03f : 0.f);
    const float sy = 1.f - 0.10f * wob - (down ? 0.05f : 0.f);
    auto r = getLocalBounds().toFloat().reduced (6.f);
    const auto cc = r.getCentre();
    g.addTransform (juce::AffineTransform::scale (sx, sy, cc.x, cc.y));

    g.setColour (kInk);
    g.fillRoundedRectangle (r.translated (0.f, down ? 2.f : 5.f), 22.f);
    auto face = r.translated (0.f, down ? 2.f : 0.f);
    g.setColour (over ? colour.brighter (0.15f) : colour);
    g.fillRoundedRectangle (face, 22.f);
    g.setColour (Colours::white.withAlpha (0.28f));
    g.fillRoundedRectangle (face.reduced (8.f, 5.f).withHeight (face.getHeight() * 0.35f), 14.f);
    g.setColour (kInk);
    g.drawRoundedRectangle (face, 22.f, 4.f);

    g.setFont (toon (fontSize));
    drawToonText (g, getButtonText(), face, juce::Justification::centred, Colours::white, 2.f);
}

// ===========================================================================
// CharKnob
// ===========================================================================
CharKnob::CharKnob (int t, const juce::String& l, Colour dial, const Anim& a) : type (t), label (l), dialColour (dial), anim (a)
{
    setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    setPopupDisplayEnabled (true, true, nullptr);
    setRotaryParameters (1.2f * kPi, 2.8f * kPi, true);
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}

void CharKnob::drawDial (Graphics& g, float cx, float cy, float R, float prop)
{
    const float a0 = 1.2f * kPi, a1 = 2.8f * kPi;
    Path track;
    track.addCentredArc (cx, cy, R, R, 0.f, a0, a1, true);
    g.setColour (kInk);
    g.strokePath (track, PathStrokeType (16.f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (Colour (0xff3b2a63));
    g.strokePath (track, PathStrokeType (9.f, PathStrokeType::curved, PathStrokeType::rounded));

    const float a = a0 + (a1 - a0) * prop;
    if (prop > 0.003f)
    {
        Path v;
        v.addCentredArc (cx, cy, R, R, 0.f, a0, a, true);
        g.setColour (dialColour);
        g.strokePath (v, PathStrokeType (9.f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // tick marks
    g.setColour (Colours::white.withAlpha (0.35f));
    for (int i = 0; i <= 10; ++i)
    {
        const float ta = a0 + (a1 - a0) * (float) i / 10.f;
        g.drawLine (cx + (R + 12.f) * std::sin (ta), cy - (R + 12.f) * std::cos (ta),
                    cx + (R + 17.f) * std::sin (ta), cy - (R + 17.f) * std::cos (ta), 2.f);
    }

    // white glove marks the value
    const Point<float> pt (cx + R * std::sin (a), cy - R * std::cos (a));
    outlineEllipse (g, Rectangle<float> (26.f, 26.f).withCentre (pt), Colours::white, 3.5f);
    g.setColour (kInk);
    g.drawLine (pt.x - 6.f, pt.y - 1.f, pt.x + 6.f, pt.y - 1.f, 2.f);
}

void CharKnob::drawBonk (Graphics& g, float cx, float cy, float val, bool drag)
{
    const float lv = anim.level;
    const float t = anim.t;
    cy += std::sin (t * 3.f) * 3.f - lv * 4.f;
    cx += std::sin (t * 55.f) * anim.burst * 6.f;

    // feet
    for (int s = -1; s <= 1; s += 2)
    {
        const float lift = std::max (0.f, std::sin (t * 6.f + (float) s)) * 3.f * (0.4f + lv);
        outlineEllipse (g, Rectangle<float> (30.f, 17.f).withCentre ({ cx + (float) s * 26.f, cy + 58.f - lift }), Colour (0xffff8c42), 3.5f);
    }

    // fuzzy body
    Path fuzz = starPath ({ cx, cy }, 26, 57.f, 66.f, t * 0.15f).createPathWithRoundedCorners (5.f);
    fuzz.applyTransform (juce::AffineTransform::scale (1.f + 0.05f * lv, 1.f - 0.05f * lv, cx, cy + 50.f));
    outlineFill (g, fuzz, Colour (0xff2ec4b6), 4.f);
    g.setColour (Colour (0xff6eeadd).withAlpha (0.7f));
    g.fillEllipse (Rectangle<float> (60.f, 30.f).withCentre ({ cx - 14.f, cy - 38.f }));

    // wobbly tuft
    for (int i = -1; i <= 1; ++i)
    {
        Path p;
        const float bx = cx + (float) i * 11.f;
        p.startNewSubPath (bx, cy - 62.f);
        p.quadraticTo (bx + std::sin (t * 4.f + (float) i) * 9.f, cy - 80.f, bx + (float) i * 8.f + std::sin (t * 5.f + (float) i) * 10.f, cy - 92.f);
        g.setColour (kInk);
        g.strokePath (p, PathStrokeType (4.5f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // the one big eye, which follows the mouse
    const Point<float> eye (cx, cy - 10.f);
    const bool blink = std::fmod (t, 3.7f) < 0.12f;
    if (blink || drag)
    {
        g.setColour (kInk);
        g.drawLine (eye.x - 25.f, eye.y, eye.x + 25.f, eye.y, 5.f);
        if (drag)
        {
            g.drawLine (eye.x - 25.f, eye.y, eye.x - 14.f, eye.y - 9.f, 4.f);
            g.drawLine (eye.x + 25.f, eye.y, eye.x + 14.f, eye.y - 9.f, 4.f);
        }
    }
    else
    {
        outlineEllipse (g, Rectangle<float> (58.f, 58.f).withCentre (eye), Colours::white, 4.f);
        Point<float> d = getMouseXYRelative().toFloat() - eye;
        const float len = d.getDistanceFromOrigin();
        if (len > 1.f)
            d = d * (std::min (len * 0.2f, 14.f) / len);
        else
            d = { 0.f, 0.f };
        const auto pc = eye + d;
        g.setColour (kInk);
        g.fillEllipse (Rectangle<float> (26.f, 26.f).withCentre (pc));
        g.setColour (Colours::white);
        g.fillEllipse (Rectangle<float> (8.f, 8.f).withCentre (pc + Point<float> (-4.f, -5.f)));
    }

    // eyebrow: gets angrier as the value goes up
    {
        const float tilt = (val - 0.5f) * 16.f;
        g.setColour (kInk);
        g.drawLine (eye.x - 26.f, eye.y - 38.f - tilt, eye.x + 26.f, eye.y - 38.f + tilt, 6.f);
    }

    // mouth opens with the output level
    const float open = 6.f + 18.f * lv + (drag ? 12.f : 0.f) + val * 6.f;
    const Point<float> mc (cx, cy + 40.f);
    g.setColour (kInk);
    g.fillEllipse (Rectangle<float> (46.f, open).withCentre (mc));
    g.setColour (Colour (0xffff5d73));
    g.fillEllipse (Rectangle<float> (24.f, open * 0.5f).withCentre ({ mc.x, mc.y + open * 0.18f }));
    g.setColour (Colours::white);
    g.fillRect (Rectangle<float> (26.f, std::min (8.f, open * 0.4f)).withPosition (mc.x - 13.f, mc.y - open * 0.5f + 1.f));
}

void CharKnob::drawSquig (Graphics& g, float cx, float cy, float val, bool drag)
{
    const float lv = anim.level;
    const float t = anim.t;
    cy += std::sin (t * 3.4f + 1.f) * 3.f - lv * 4.f;
    cx += std::sin (t * 55.f + 2.f) * anim.burst * 6.f;

    juce::Graphics::ScopedSaveState ss (g);
    g.addTransform (juce::AffineTransform::rotation (std::sin (t * 1.7f) * 0.07f + (val - 0.5f) * 0.12f, cx, cy + 62.f));

    // springy antennae
    for (int s = -1; s <= 1; s += 2)
    {
        const float sway = std::sin (t * 4.f + (float) s * 1.3f + lv * 3.f) * 12.f;
        const float bx = cx + (float) s * 16.f;
        Path p;
        p.startNewSubPath (bx, cy - 60.f);
        p.quadraticTo (bx + (float) s * 8.f + sway * 0.5f, cy - 82.f, bx + (float) s * 14.f + sway, cy - 98.f);
        g.setColour (kInk);
        g.strokePath (p, PathStrokeType (4.f, PathStrokeType::curved, PathStrokeType::rounded));
        outlineEllipse (g, Rectangle<float> (14.f, 14.f).withCentre ({ bx + (float) s * 14.f + sway, cy - 100.f }), Colour (0xffffe066), 3.5f);
    }

    // boots
    for (int s = -1; s <= 1; s += 2)
        outlineEllipse (g, Rectangle<float> (34.f, 18.f).withCentre ({ cx + (float) s * 24.f, cy + 66.f }), Colour (0xffffd23f), 3.5f);

    // body
    Path body;
    body.addRoundedRectangle (cx - 42.f, cy - 62.f, 84.f, 130.f, 42.f);
    outlineFill (g, body, Colour (0xffff7b24), 4.f);
    g.setColour (Colour (0xffffc58a));
    g.fillEllipse (Rectangle<float> (52.f, 56.f).withCentre ({ cx, cy + 34.f }));

    // spiral eyes
    for (int s = -1; s <= 1; s += 2)
    {
        const Point<float> ec (cx + (float) s * 21.f, cy - 22.f);
        outlineEllipse (g, Rectangle<float> (40.f, 40.f).withCentre (ec), Colours::white, 3.5f);
        Path sp;
        const float spin = t * (2.f + val * 8.f + (drag ? 6.f : 0.f)) * (float) -s;
        for (int i = 0; i <= 40; ++i)
        {
            const float th = (float) i * 0.16f;
            const float rr = th * 2.9f;
            const Point<float> pt (ec.x + rr * std::cos (th + spin), ec.y + rr * std::sin (th + spin));
            if (i == 0)
                sp.startNewSubPath (pt);
            else
                sp.lineTo (pt);
        }
        g.setColour (kInk);
        g.strokePath (sp, PathStrokeType (2.6f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // grin with teeth
    const float open = 6.f + 16.f * lv + (drag ? 10.f : 0.f);
    Path mouth;
    mouth.startNewSubPath (cx - 26.f, cy + 12.f);
    mouth.quadraticTo (cx, cy + 12.f + 18.f + open, cx + 26.f, cy + 12.f);
    mouth.closeSubPath();
    outlineFill (g, mouth, kInk, 3.f);
    g.setColour (Colours::white);
    g.fillRect (Rectangle<float> (36.f, 7.f).withPosition (cx - 18.f, cy + 13.f));
    g.setColour (kInk);
    for (int i = 1; i < 4; ++i)
        g.drawLine (cx - 18.f + (float) i * 9.f, cy + 13.f, cx - 18.f + (float) i * 9.f, cy + 20.f, 1.5f);
}

void CharKnob::paint (Graphics& g)
{
    const float val = (float) valueToProportionOfLength (getValue());
    const bool drag = isMouseButtonDown();
    const float cx = (float) getWidth() * 0.5f;
    const float cy = 118.f;

    drawDial (g, cx, cy, 100.f, val);
    if (type == 0)
        drawBonk (g, cx, cy, val, drag);
    else
        drawSquig (g, cx, cy, val, drag);

    const auto lab = Rectangle<float> (0.f, (float) getHeight() - 30.f, (float) getWidth(), 24.f);
    drawToonText (g, label + "  " + juce::String (juce::roundToInt (val * 100.f)) + "%", lab, juce::Justification::centred, Colours::white, 1.5f);
}

// ===========================================================================
// FxPanel
// ===========================================================================
FxPanel::FxPanel (juce::AudioProcessorValueTreeState& state, const EffectDef& d, int index, const Anim& a)
    : apvts (state), def (d), anim (a), colour (Colour::fromHSV ((float) index / (float) NUM_FX, 0.62f, 0.98f, 1.f))
{
    addAndMakeVisible (lock);
    lockAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, def.lockId, lock);

    for (size_t k = 0; k < def.params.size(); ++k)
    {
        auto s = std::make_unique<juce::Slider>();
        s->setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s->setPopupDisplayEnabled (true, true, nullptr);
        s->setColour (juce::Slider::rotarySliderFillColourId, k == 0 ? Colour (0xffffd23f) : colour);
        addAndMakeVisible (*s);
        attachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, def.params[k].id, *s));
        sliders.push_back (std::move (s));
    }
}

void FxPanel::tick()
{
    const float amt = apvts.getRawParameterValue (def.params[0].id)->load();
    if (amt > 0.01f || amt != lastAmt)
        repaint();
    lastAmt = amt;
}

void FxPanel::paint (Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (4.f);
    const float amt = apvts.getRawParameterValue (def.params[0].id)->load();
    const bool active = amt > 0.01f;

    g.setColour (kInk);
    g.fillRoundedRectangle (b.translated (3.f, 4.f), 13.f);
    g.setColour (Colour (0xff2c1b50));
    g.fillRoundedRectangle (b, 13.f);

    // title strip
    {
        juce::Graphics::ScopedSaveState ss (g);
        Path clip;
        clip.addRoundedRectangle (b.getX(), b.getY(), b.getWidth(), 27.f, 13.f, 13.f, true, true, false, false);
        g.reduceClipRegion (clip);
        g.setColour (active ? colour : colour.withMultipliedSaturation (0.4f).withMultipliedBrightness (0.55f));
        g.fillRect (b.withHeight (27.f));
        if (active)
        {
            g.setColour (Colours::white.withAlpha (0.28f));
            const float off = std::fmod (anim.t * (20.f + 60.f * amt), 24.f);
            for (float x = b.getX() - 30.f + off; x < b.getRight() + 30.f; x += 24.f)
            {
                Path stripe;
                stripe.addQuadrilateral (x, b.getY(), x + 10.f, b.getY(), x - 6.f, b.getY() + 27.f, x - 16.f, b.getY() + 27.f);
                g.fillPath (stripe);
            }
        }
    }

    g.setColour (kInk);
    g.drawRoundedRectangle (b, 13.f, active ? 4.f : 3.f);
    g.drawLine (b.getX(), b.getY() + 27.f, b.getRight(), b.getY() + 27.f, 3.f);

    const float hop = active ? std::sin (anim.t * 8.f + amt * 6.f) * 1.5f : 0.f;
    g.setFont (toon (15.f));
    drawToonText (g, def.name, Rectangle<float> (b.getX() + 8.f, b.getY() + hop, b.getWidth() - 62.f, 27.f),
                  juce::Justification::centredLeft, Colours::white, 1.2f);

    g.setColour (Colours::white.withAlpha (0.8f));
    g.setFont (toon (10.f));
    for (size_t i = 0; i < sliders.size(); ++i)
        g.drawText (def.params[i].label, Rectangle<int> (sliders[i]->getX() - 4, sliders[i]->getBottom() - 2, sliders[i]->getWidth() + 8, 12),
                    juce::Justification::centred, false);
}

void FxPanel::resized()
{
    auto r = getLocalBounds().reduced (4);
    lock.setBounds (r.getRight() - 50, r.getY() + 4, 46, 19);

    auto area = r.withTrimmedTop (32).reduced (3, 0);
    const int cols = 3;
    const int cw = area.getWidth() / cols;
    const int ks = juce::jmin (cw - 2, 46);
    for (size_t i = 0; i < sliders.size(); ++i)
    {
        const int col = (int) i % cols;
        const int row = (int) i / cols;
        sliders[i]->setBounds (area.getX() + col * cw + (cw - ks) / 2, area.getY() + row * (ks + 16), ks, ks);
    }
}

// ===========================================================================
// Editor
// ===========================================================================
TunezEditor::TunezEditor (TunezProcessor& p) : juce::AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);
    setSize (1120, 740);

    addAndMakeVisible (randomBtn);
    randomBtn.onClick = [this] { proc.requestRandomize(); };
    addAndMakeVisible (backBtn);
    backBtn.onClick = [this] { proc.requestBack(); };

    addAndMakeVisible (shuffleBtn);
    shuffleAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "shuffle_order", shuffleBtn);

    for (auto* s : { &densitySlider, &chaosSlider })
    {
        s->setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s->setPopupDisplayEnabled (true, true, nullptr);
        s->setColour (juce::Slider::rotarySliderFillColourId, Colour (0xffff7bd0));
        addAndMakeVisible (*s);
    }
    densityAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "density", densitySlider);
    chaosAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "chaos", chaosSlider);

    addAndMakeVisible (bonk);
    addAndMakeVisible (squig);
    mixAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "mix", bonk);
    powerAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "intensity", squig);

    int i = 0;
    for (const auto& d : effectDefs())
    {
        panels.push_back (std::make_unique<FxPanel> (proc.apvts, d, i++, anim));
        addAndMakeVisible (*panels.back());
    }

    lastRandCount = proc.randomizeCount.load();
    startTimerHz (30);
}

TunezEditor::~TunezEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void TunezEditor::triggerBurst()
{
    anim.burst = 1.f;
    static const char* words[] = { "BOING!", "ZAP!", "WHAM!", "KAPOW!", "BLORP!", "SPLAT!", "ZOOM!", "BONK!", "WOOP!" };
    burstText = words[rnd.nextInt (9)];
    burstLife = 1.f;
    burstRot = (rnd.nextFloat() - 0.5f) * 0.5f;
    burstX = (float) getWidth() * 0.5f + (rnd.nextFloat() - 0.5f) * 120.f;
    burstY = 72.f;

    const float cx = (float) getWidth() * 0.5f, cy = 130.f;
    for (int k = 0; k < 46; ++k)
    {
        const float ang = rnd.nextFloat() * 2.f * kPi;
        const float sp = 3.f + rnd.nextFloat() * 9.f;
        particles.push_back ({ cx, cy, std::cos (ang) * sp, std::sin (ang) * sp - 3.f, 1.f, 0.8f + rnd.nextFloat() * 0.8f,
                               5.f + rnd.nextFloat() * 9.f, rnd.nextFloat() * 6.f, (rnd.nextFloat() - 0.5f) * 0.5f,
                               Colour::fromHSV (rnd.nextFloat(), 0.8f, 1.f, 1.f), rnd.nextInt (3) });
    }
}

void TunezEditor::timerCallback()
{
    anim.t += 1.f / 30.f;
    anim.level += (proc.outLevel.load() - anim.level) * 0.35f;
    anim.burst *= 0.9f;
    if (anim.burst < 0.01f)
        anim.burst = 0.f;

    const int rc = proc.randomizeCount.load();
    if (rc != lastRandCount)
    {
        lastRandCount = rc;
        triggerBurst();
    }

    bool anyParticles = ! particles.empty() || burstLife > 0.f;
    for (auto& p : particles)
    {
        p.x += p.vx;
        p.y += p.vy;
        p.vy += 0.45f;
        p.vx *= 0.985f;
        p.rot += p.vr;
        p.life -= 1.f / (30.f * p.maxLife);
    }
    particles.erase (std::remove_if (particles.begin(), particles.end(), [] (const Particle& p) { return p.life <= 0.f; }), particles.end());
    burstLife = std::max (0.f, burstLife - 0.04f);

    for (auto& pn : panels)
        pn->tick();

    const int ri = proc.recipeIndex.load();
    const bool labelChanged = ri != recipeShown;
    recipeShown = ri;

    if (anyParticles || labelChanged)
        repaint();
    else
        repaint (0, 0, getWidth(), headerH);
}

void TunezEditor::paint (Graphics& g)
{
    // body
    g.setGradientFill (juce::ColourGradient (Colour (0xff261448), 0.f, (float) headerH, Colour (0xff130a26), 0.f, (float) getHeight(), false));
    g.fillRect (0, headerH, getWidth(), getHeight() - headerH);

    // header: slowly spinning sunburst
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (0, 0, getWidth(), headerH);
        const float cx = (float) getWidth() * 0.5f, cy = 120.f, L = 1400.f;
        const int rays = 28;
        const float rot = anim.t * 0.12f;
        g.setColour (Colour (0xffffc83a));
        g.fillRect (0, 0, getWidth(), headerH);
        g.setColour (Colour (0xffffa81f));
        for (int i = 0; i < rays; i += 2)
        {
            const float a0 = rot + (float) i * 2.f * kPi / (float) rays;
            const float a1 = rot + (float) (i + 1) * 2.f * kPi / (float) rays;
            Path w;
            w.addTriangle (cx, cy, cx + L * std::cos (a0), cy + L * std::sin (a0), cx + L * std::cos (a1), cy + L * std::sin (a1));
            g.fillPath (w);
        }
    }
    g.setColour (kInk);
    g.fillRect (0, headerH - 3, getWidth(), 5);

    // bouncing title
    static const char* letters[] = { "T", "U", "N", "E", "Z" };
    static const uint32_t cols[] = { 0xffff3b30, 0xff2ec4b6, 0xff7a5cff, 0xffff7bd0, 0xff2f80ed };
    const float cellW = 62.f;
    const float x0 = (float) getWidth() * 0.5f - cellW * 2.5f;
    for (int i = 0; i < 5; ++i)
    {
        juce::Graphics::ScopedSaveState ss (g);
        const float bounce = std::sin (anim.t * 4.f + (float) i * 0.9f) * 6.f - anim.burst * 8.f;
        const float tilt = std::sin (anim.t * 3.f + (float) i * 1.7f) * 0.12f;
        const float lx = x0 + (float) i * cellW + cellW * 0.5f;
        g.addTransform (juce::AffineTransform::rotation (tilt, lx, 44.f + bounce));
        g.setFont (toon (70.f));
        drawToonText (g, letters[i], Rectangle<float> (x0 + (float) i * cellW, 4.f + bounce, cellW, 80.f),
                      juce::Justification::centred, Colour (cols[i]), 3.f);
    }

    // recipe tag
    const int ri = proc.recipeIndex.load();
    g.setFont (toon (15.f));
    const juce::String tag = ri >= 0 ? ("combo: " + juce::String (recipes()[(size_t) ri].name)) : "freestyle";
    drawToonText (g, tag, Rectangle<float> (300.f, 172.f, 520.f, 18.f), juce::Justification::centred, Colours::white, 1.5f);

    // labels for the small knobs
    g.setFont (toon (12.f));
    drawToonText (g, "DENSITY", Rectangle<float> (556.f, 236.f, 74.f, 14.f), juce::Justification::centred, Colours::white, 1.2f);
    drawToonText (g, "CHAOS", Rectangle<float> (636.f, 236.f, 74.f, 14.f), juce::Justification::centred, Colours::white, 1.2f);
}

void TunezEditor::paintOverChildren (Graphics& g)
{
    for (const auto& p : particles)
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.addTransform (juce::AffineTransform::rotation (p.rot, p.x, p.y));
        const float s = p.size * std::min (1.f, p.life * 2.f);
        g.setColour (kInk);
        if (p.shape == 0)
            g.fillPath (starPath ({ p.x, p.y }, 5, s * 0.5f, s * 1.1f, 0.f), juce::AffineTransform::scale (1.2f, 1.2f, p.x, p.y));
        else if (p.shape == 1)
            g.fillEllipse (Rectangle<float> (s * 2.4f, s * 2.4f).withCentre ({ p.x, p.y }));
        else
            g.fillRect (Rectangle<float> (s * 2.4f, s * 1.2f).withCentre ({ p.x, p.y }));
        g.setColour (p.col);
        if (p.shape == 0)
            g.fillPath (starPath ({ p.x, p.y }, 5, s * 0.5f, s));
        else if (p.shape == 1)
            g.fillEllipse (Rectangle<float> (s * 1.8f, s * 1.8f).withCentre ({ p.x, p.y }));
        else
            g.fillRect (Rectangle<float> (s * 1.8f, s * 0.8f).withCentre ({ p.x, p.y }));
    }

    if (burstLife > 0.f)
    {
        const float pop = std::min (1.f, (1.f - burstLife) * 6.f);
        const float scale = (0.4f + 0.7f * pop) * (burstLife < 0.3f ? burstLife / 0.3f : 1.f);
        juce::Graphics::ScopedSaveState ss (g);
        g.addTransform (juce::AffineTransform::rotation (burstRot, burstX, burstY).followedBy (juce::AffineTransform::scale (scale, scale, burstX, burstY)));
        Path star = starPath ({ burstX, burstY }, 12, 52.f, 86.f, anim.t * 0.5f);
        outlineFill (g, star, Colour (0xffffef5a), 5.f);
        g.setFont (toon (28.f));
        drawToonText (g, burstText, Rectangle<float> (burstX - 80.f, burstY - 18.f, 160.f, 36.f), juce::Justification::centred, Colour (0xffff3b30), 2.f);
    }
}

void TunezEditor::resized()
{
    bonk.setBounds (14, 8, 250, 238);
    squig.setBounds (getWidth() - 264, 8, 250, 238);

    randomBtn.setBounds (330, 88, 460, 82);
    backBtn.setBounds (300, 192, 100, 44);
    shuffleBtn.setBounds (410, 198, 130, 32);
    densitySlider.setBounds (556, 178, 56, 56);
    chaosSlider.setBounds (636, 178, 56, 56);

    auto grid = getLocalBounds().withTrimmedTop (headerH).reduced (8, 4);
    const int cols = 7, rows = 3;
    const int w = grid.getWidth() / cols;
    const int h = grid.getHeight() / rows;
    for (size_t i = 0; i < panels.size(); ++i)
    {
        const int cx = (int) i % cols;
        const int cy = (int) i / cols;
        panels[i]->setBounds (grid.getX() + cx * w, grid.getY() + cy * h, w, h);
    }
}
