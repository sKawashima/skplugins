#include "Views.h"

namespace sora
{
namespace
{
/**
    部品の倍率 (設計の座標に対する今の大きさ)。エディターの幅から求める。一番外の部品は、VST3 でホストが
    表示の倍率 (Windows の 150% など) を掛けるとその倍率ぶん広くなり、エディターの中ではすでに倍率が
    掛かっているので、文字や線が二重に大きくなる (HOMURA Saturator と同じ)
*/
float scaleOf (const juce::Component& c)
{
    const juce::Component* editor = c.findParentComponentOfClass<juce::AudioProcessorEditor>();
    if (editor == nullptr)
        editor = c.getTopLevelComponent();
    return editor != nullptr ? juce::jmax (0.5f, static_cast<float> (editor->getWidth()) / theme::designWidth) : 1.0f;
}

/** 輪の角度: 左下 (-135°) から右下 (+135°) まで。0 は真上 */
constexpr float startAngle = -0.75f * juce::MathConstants<float>::pi;
constexpr float sweep = 1.5f * juce::MathConstants<float>::pi;

void arc (juce::Graphics& g, juce::Point<float> c, float r, float from, float to, float width, juce::Colour colour)
{
    if (std::abs (to - from) < 0.002f)
        return;
    juce::Path p;
    p.addCentredArc (c.x, c.y, r, r, 0.0f, startAngle + sweep * from, startAngle + sweep * to, true);
    g.setColour (colour);
    g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
} // namespace

// ---- つまみ ----

Knob::Knob (juce::String l, Size sz, const theme::Colours& c)
    : juce::Slider (juce::Slider::RotaryVerticalDrag, juce::Slider::NoTextBox), label (std::move (l)), size (sz), colours (c)
{
    setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    setTitle (label);
    // 値を変える操作は上下のドラッグだけにする (シリーズのほかのプラグインとそろえる)
    setScrollWheelEnabled (false);
    setVelocityModeParameters (1.0, 1, 0.0, false);
}

void Knob::paint (juce::Graphics& g)
{
    const float s = scaleOf (*this);
    const auto b = getLocalBounds().toFloat();
    const float pos = static_cast<float> (valueToProportionOfLength (getValue()));
    const juce::String text = valueText ? valueText (getValue()) : juce::String (getValue(), 1);

    if (size == Size::big)
    {
        // 画面の案: 100 × 100 の箱に、溝と値の輪 (半径 40・太さ 6) と、地の円 (半径 31)
        const float box = std::min (b.getWidth(), b.getHeight());
        const float k = box / 100.0f;
        const auto c = b.getCentre();
        arc (g, c, 40.0f * k, 0.0f, 1.0f, 6.0f * k, colours.line);
        arc (g, c, 40.0f * k, 0.0f, pos, 6.0f * k, colours.accent);
        g.setColour (colours.panel);
        g.fillEllipse (juce::Rectangle<float> (62.0f * k, 62.0f * k).withCentre (c));
        g.setColour (colours.line);
        g.drawEllipse (juce::Rectangle<float> (62.0f * k, 62.0f * k).withCentre (c), std::max (1.0f, 0.6f * k));
        g.setColour (theme::ink);
        g.setFont (theme::font (13.0f * k, true));
        g.drawText (text, juce::Rectangle<float> (c.x - 30.0f * k, c.y - 11.0f * k, 60.0f * k, 14.0f * k),
                    juce::Justification::centred);
        g.setColour (colours.dim);
        g.setFont (theme::font (7.0f * k, false, 0.07f));
        g.drawText (label.toUpperCase(), juce::Rectangle<float> (c.x - 30.0f * k, c.y + 6.0f * k, 60.0f * k, 9.0f * k),
                    juce::Justification::centred);
        return;
    }

    // 小: 上に 48 × 48 の輪、その下に値 (12) とラベル (11)
    const float ring = 48.0f * s;
    const float k = ring / 100.0f;
    const juce::Point<float> c (b.getCentreX(), ring * 0.5f);
    arc (g, c, 36.0f * k, 0.0f, 1.0f, 8.0f * k, colours.line);
    arc (g, c, 36.0f * k, 0.0f, pos, 8.0f * k, colours.accent);
    if (effectiveProportion >= 0.0f)
        arc (g, c, 47.0f * k, pos, effectiveProportion, 3.0f * k, theme::ink);
    g.setColour (colours.panel);
    g.fillEllipse (juce::Rectangle<float> (50.0f * k, 50.0f * k).withCentre (c));
    g.setColour (colours.line);
    g.drawEllipse (juce::Rectangle<float> (50.0f * k, 50.0f * k).withCentre (c), std::max (1.0f, 0.6f * k * 2.0f));

    g.setColour (theme::ink);
    g.setFont (theme::font (12.0f * s));
    g.drawText (text, juce::Rectangle<float> (0.0f, ring + 3.0f * s, b.getWidth(), 15.0f * s), juce::Justification::centred);
    g.setColour (colours.dim);
    g.setFont (theme::font (11.0f * s));
    g.drawText (label, juce::Rectangle<float> (0.0f, ring + 21.0f * s, b.getWidth(), 14.0f * s), juce::Justification::centred);
}

// ---- 3 つから 1 つ ----

ChoiceRow::ChoiceRow (juce::RangedAudioParameter& parameter, const theme::Colours& c)
    : colours (c), attachment (parameter, [this] (float v) {
          selected = juce::roundToInt (v);
          repaint();
      })
{
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (&parameter))
        choices = choice->choices;
    setTitle (parameter.getName (64));
    attachment.sendInitialUpdate();
}

void ChoiceRow::paint (juce::Graphics& g)
{
    const float s = scaleOf (*this);
    const auto b = getLocalBounds().toFloat();
    const int n = std::max (1, choices.size());
    const float gap = 4.0f * s;
    const float w = (b.getWidth() - gap * static_cast<float> (n - 1)) / static_cast<float> (n);
    for (int i = 0; i < n; ++i)
    {
        const juce::Rectangle<float> r (static_cast<float> (i) * (w + gap), 0.0f, w, b.getHeight());
        const bool on = i == selected;
        if (on)
        {
            g.setColour (colours.accent);
            g.fillRoundedRectangle (r, 5.0f * s);
        }
        else
        {
            g.setColour (colours.line);
            g.drawRoundedRectangle (r.reduced (0.5f), 5.0f * s, 1.0f);
        }
        g.setColour (on ? colours.accentInk : colours.dim);
        g.setFont (theme::font (11.0f * s, on));
        g.drawText (choices[i], r, juce::Justification::centred);
    }
}

void ChoiceRow::mouseDown (const juce::MouseEvent& e)
{
    const int n = std::max (1, choices.size());
    const int i = juce::jlimit (0, n - 1, static_cast<int> (e.position.x / static_cast<float> (getWidth()) * static_cast<float> (n)));
    if (i != selected)
        attachment.setValueAsCompleteGesture (static_cast<float> (i));
}

// ---- オン / オフ ----

ToggleBox::ToggleBox (juce::String text, const theme::Colours& c) : juce::Button (text), colours (c)
{
    setClickingTogglesState (true);
}

void ToggleBox::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const float s = scaleOf (*this);
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool on = getToggleState();
    if (on)
    {
        g.setColour (colours.accent);
        g.fillRoundedRectangle (r, 8.0f * s);
    }
    g.setColour (on ? colours.accent : (highlighted ? colours.dim : colours.line));
    g.drawRoundedRectangle (r, 8.0f * s, 1.0f);
    g.setColour (on ? colours.accentInk : (highlighted ? theme::ink : colours.dim));
    g.setFont (theme::font (13.0f * s, on));
    g.drawText (getButtonText(), r, juce::Justification::centred);
}

// ---- 天気の一覧 ----

WeatherList::WeatherList (const theme::Colours& c) : colours (c)
{
    setWantsKeyboardFocus (true);
    setTitle ("Weather");
}

void WeatherList::setRowHeight (float h)
{
    rowHeight = h;
    setSize (getWidth(), juce::roundToInt (rowHeight * static_cast<float> (weathers.size())));
    repaint();
}

void WeatherList::setSelected (int index)
{
    if (index == selected)
        return;
    selected = index;
    repaint();
}

void WeatherList::paint (juce::Graphics& g)
{
    const float s = scaleOf (*this);
    const float w = static_cast<float> (getWidth());
    for (size_t i = 0; i < weathers.size(); ++i)
    {
        const juce::Rectangle<float> row (0.0f, rowHeight * static_cast<float> (i), w, rowHeight);
        const bool on = static_cast<int> (i) == selected;
        if (on)
        {
            g.setColour (colours.accent);
            g.fillRoundedRectangle (row, 6.0f * s);
        }
        // 天気ごとの色の点 (その天気のアクセント)
        const float dot = 10.0f * s;
        g.setColour (juce::Colour (weathers[i].palette.accent));
        g.fillEllipse (row.getX() + 8.0f * s, row.getCentreY() - dot * 0.5f, dot, dot);
        if (on)
        {
            g.setColour (colours.accentInk.withAlpha (0.35f));
            g.drawEllipse (row.getX() + 8.0f * s, row.getCentreY() - dot * 0.5f, dot, dot, 1.0f);
        }
        g.setColour (on ? colours.accentInk : (static_cast<int> (i) == hovered ? theme::ink : colours.dim));
        g.setFont (theme::font (13.0f * s, on));
        g.drawText (weathers[i].name, row.withTrimmedLeft (26.0f * s), juce::Justification::centredLeft);
    }
}

void WeatherList::mouseDown (const juce::MouseEvent& e)
{
    const int i = static_cast<int> (e.position.y / rowHeight);
    if (i >= 0 && i < static_cast<int> (weathers.size()) && onPick)
        onPick (i);
    grabKeyboardFocus();
}

void WeatherList::mouseMove (const juce::MouseEvent& e)
{
    const int i = static_cast<int> (e.position.y / rowHeight);
    if (i != hovered)
    {
        hovered = i;
        repaint();
    }
}

void WeatherList::mouseExit (const juce::MouseEvent&)
{
    hovered = -1;
    repaint();
}

bool WeatherList::keyPressed (const juce::KeyPress& key)
{
    const int n = static_cast<int> (weathers.size());
    int next = -1;
    if (key == juce::KeyPress::downKey)
        next = selected < 0 ? 0 : (selected + 1) % n;
    else if (key == juce::KeyPress::upKey)
        next = selected < 0 ? n - 1 : (selected + n - 1) % n;
    if (next < 0)
        return false;
    if (onPick)
        onPick (next);
    return true;
}

} // namespace sora
