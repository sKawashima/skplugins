#include "Views.h"

#include "Theme.h"

#include <cmath>

namespace shime
{

namespace
{
float scaleOf (const juce::Component& c)
{
    if (const auto* top = c.getTopLevelComponent())
        return juce::jmax (0.5f, top->getWidth() / theme::designWidth);
    return 1.0f;
}

void strokeArc (juce::Graphics& g, juce::Point<float> c, float r, float a0, float a1, float width)
{
    if (std::abs (a1 - a0) < 1.0e-4f)
        return;
    juce::Path p;
    p.addCentredArc (c.x, c.y, r, r, 0.0f, juce::jmin (a0, a1), juce::jmax (a0, a1), true);
    g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
} // namespace

// ---- つまみ ----

Knob::Knob (juce::String l, bool isBipolar)
    : juce::Slider (juce::Slider::RotaryVerticalDrag, juce::Slider::NoTextBox), label (std::move (l)), bipolar (isBipolar),
      accent (theme::modeAccent[0])
{
    setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    // 値を変える操作は上下のドラッグだけにする (NAGI EQ / KOWANE と同じ。Issue #33)
    setScrollWheelEnabled (false);
    setVelocityModeParameters (1.0, 1, 0.0, false);
}

void Knob::setAccent (juce::Colour c)
{
    accent = c;
    repaint();
}

void Knob::paint (juce::Graphics& g)
{
    const float s = scaleOf (*this);
    const auto b = getLocalBounds().toFloat();
    const float d = knobDiameter;
    const auto c = juce::Point<float> (b.getCentreX(), d * 0.5f + 2.0f);
    const float r = d * 0.5f - 4.0f * s;
    const float w = juce::jmax (2.0f, 5.0f * s);
    const auto rotary = getRotaryParameters();
    const float a0 = rotary.startAngleRadians, a1 = rotary.endAngleRadians;
    auto angleFor = [&] (double v)
    { return a0 + static_cast<float> (valueToProportionOfLength (juce::jlimit (getMinimum(), getMaximum(), v))) * (a1 - a0); };

    const double value = getValue();
    const double added = extra ? extra() : 0.0;
    const float start = bipolar ? angleFor (0.5 * (getMinimum() + getMaximum())) : a0;
    const float at = angleFor (value);
    const float tip = angleFor (value + added);

    g.setColour (theme::control);
    g.fillEllipse (c.x - r + 8.0f * s, c.y - r + 8.0f * s, (r - 8.0f * s) * 2.0f, (r - 8.0f * s) * 2.0f);
    g.setColour (theme::track);
    strokeArc (g, c, r, a0, a1, w);
    g.setColour (accent);
    strokeArc (g, c, r, start, at, w);
    // Link の持ち上げはマイナスにもなる (Link をオンに戻したあとで Reduction を下げたとき)
    const bool linked = std::abs (added) >= 0.05;
    if (linked)
    {
        g.setColour (theme::link);
        strokeArc (g, c, r, juce::jmin (at, tip), juce::jmax (at, tip), w);
    }
    g.setColour (linked ? theme::link : theme::ink);
    g.drawLine ({c.getPointOnCircumference (r - 14.0f * s, tip), c.getPointOnCircumference (r - 30.0f * s, tip)},
                juce::jmax (2.0f, 3.0f * s));

    float y = c.y + d * 0.5f + 8.0f * s;
    g.setColour (theme::ink);
    g.setFont (theme::font (14.0f * s, 0.04f));
    g.drawText (label, juce::Rectangle<float> (b.getX(), y, b.getWidth(), 18.0f * s), juce::Justification::centred);
    y += 19.0f * s;
    g.setColour (theme::ink.withAlpha (0.7f));
    g.setFont (theme::font (14.0f * s));
    g.drawText (valueText ? valueText() : getTextFromValue (value), juce::Rectangle<float> (b.getX(), y, b.getWidth(), 18.0f * s),
                juce::Justification::centred);
    if (note)
        if (const auto n = note(); n.isNotEmpty())
        {
            y += 18.0f * s;
            g.setColour (theme::link);
            g.setFont (theme::font (12.0f * s));
            g.drawText (n, juce::Rectangle<float> (b.getX(), y, b.getWidth(), 16.0f * s), juce::Justification::centred);
        }
}

// ---- VU ----

float VuMeter::positionFor (float db)
{
    return std::pow (10.0f, (db - 3.0f) / 20.0f);
}

void VuMeter::update (float reductionDb, double seconds)
{
    // 臨界減衰の 2 次の動き。ω = 22 rad/s で、1 - (1 + ωt)e^(-ωt) が 0.3 秒で 0.99 になる
    constexpr float omega = 22.0f;
    const float target = positionFor (-juce::jmax (0.0f, reductionDb));
    const int steps = juce::jmax (1, static_cast<int> (std::ceil (seconds / 0.002)));
    const float dt = static_cast<float> (seconds) / static_cast<float> (steps);
    for (int i = 0; i < steps; ++i)
    {
        velocity += (omega * omega * (target - position) - 2.0f * omega * velocity) * dt;
        position = juce::jlimit (0.0f, 1.05f, position + velocity * dt);
    }
    repaint();
}

void VuMeter::paint (juce::Graphics& g)
{
    const float s = scaleOf (*this);
    const auto b = getLocalBounds().toFloat();
    g.setColour (theme::vuFace);
    g.fillRoundedRectangle (b, 6.0f * s);

    // 支点は文字盤の下の外。針は -48° (左端) 〜 +48° (右端) を振れる
    const auto pivot = juce::Point<float> (b.getCentreX(), b.getBottom() + b.getHeight() * 0.32f);
    const float radius = b.getHeight() * 1.2f;
    const float span = juce::degreesToRadians (44.0f);
    auto angleFor = [&] (float pos) { return -span + 2.0f * span * pos; };
    auto point = [&] (float pos, float rr) { return pivot.getPointOnCircumference (rr, angleFor (pos)); };

    juce::Graphics::ScopedSaveState clip (g);
    g.reduceClipRegion (b.toNearestInt());

    // 目盛りの弧と、0 の右の赤い帯
    const float arcR = radius * 0.82f;
    g.setColour (theme::vuInk);
    strokeArc (g, pivot, arcR, angleFor (positionFor (-20.0f)), angleFor (positionFor (0.0f)), 1.2f * s);
    g.setColour (theme::vuRed);
    strokeArc (g, pivot, arcR + 3.0f * s, angleFor (positionFor (0.0f)), angleFor (1.0f), 6.0f * s);

    g.setFont (theme::font (11.0f * s));
    for (const float db : {-20.0f, -10.0f, -7.0f, -5.0f, -3.0f, -2.0f, -1.0f, 0.0f, 1.0f, 2.0f, 3.0f})
    {
        const float pos = positionFor (db);
        const bool red = db > 0.0f;
        g.setColour (red ? theme::vuRed : theme::vuInk);
        g.drawLine ({point (pos, arcR), point (pos, arcR - 10.0f * s)}, (db == 0.0f ? 2.2f : 1.5f) * s);
        const auto label = point (pos, arcR + 14.0f * s);
        const juce::String text = db > 0.0f ? "+" + juce::String (static_cast<int> (db)) : juce::String (static_cast<int> (db));
        g.drawText (text, juce::Rectangle<float> (28.0f * s, 14.0f * s).withCentre (label), juce::Justification::centred);
    }
    g.setColour (theme::vuInk.withAlpha (0.7f));
    g.setFont (theme::font (11.0f * s, 0.12f));
    g.drawText ("GAIN REDUCTION (dB)",
                juce::Rectangle<float> (b.getX(), b.getBottom() - 30.0f * s, b.getWidth(), 14.0f * s),
                juce::Justification::centred);

    g.setColour (theme::vuRed);
    g.drawLine ({point (position, radius * 0.45f), point (position, arcR + 6.0f * s)}, 2.0f * s);
}

// ---- ボタン ----

PillButton::PillButton (juce::String text, Style st) : juce::Button (std::move (text)), style (st), accent (theme::modeAccent[0])
{
    setClickingTogglesState (style != Style::segment);
}

void PillButton::setAccent (juce::Colour c)
{
    accent = c;
    repaint();
}

void PillButton::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const float s = scaleOf (*this);
    const auto b = getLocalBounds().toFloat().reduced (0.5f);
    const bool on = getToggleState();
    const float corner = style == Style::segment ? 6.0f * s : b.getHeight() * 0.5f;

    juce::Colour text = theme::ink;
    if (style == Style::segment)
    {
        if (on)
        {
            g.setColour (accent);
            g.fillRoundedRectangle (b, corner);
        }
        else
            text = theme::ink.withAlpha (highlighted ? 0.85f : 0.6f);
    }
    else
    {
        const auto fill = style == Style::link ? theme::link : accent;
        if (on)
        {
            g.setColour (fill);
            g.fillRoundedRectangle (b, corner);
            text = style == Style::link ? theme::panel : juce::Colours::white;
        }
        else
        {
            g.setColour (juce::Colours::white.withAlpha (highlighted ? 0.12f : 0.07f));
            g.fillRoundedRectangle (b, corner);
            g.setColour (juce::Colours::white.withAlpha (0.25f));
            g.drawRoundedRectangle (b, corner, 1.0f);
        }
    }
    g.setColour (text);
    g.setFont (theme::font (13.5f * s, 0.02f));
    g.drawText (getButtonText(), b, juce::Justification::centred);
}

} // namespace shime
