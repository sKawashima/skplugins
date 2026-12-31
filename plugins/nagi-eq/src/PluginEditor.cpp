#include "PluginEditor.h"

#include "Theme.h"

namespace nagi
{

namespace
{
constexpr int defaultWidth = 800, defaultHeight = 500;
constexpr int minWidth = 640, minHeight = 400, maxWidth = 1920, maxHeight = 1200;

juce::Font font (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
}

float scaleFor (const juce::Component& c)
{
    return juce::jlimit (0.8f, 2.4f,
                         juce::jmin (c.getWidth() / static_cast<float> (defaultWidth),
                                     c.getHeight() / static_cast<float> (defaultHeight)));
}
} // namespace

// ---- LookAndFeel ----

NagiLookAndFeel::NagiLookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, theme::background);
    setColour (juce::PopupMenu::backgroundColourId, theme::popup);
    setColour (juce::PopupMenu::textColourId, theme::ink);
    setColour (juce::PopupMenu::headerTextColourId, theme::dim);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, theme::accent.withAlpha (0.22f));
    setColour (juce::PopupMenu::highlightedTextColourId, theme::ink);
}

juce::Font NagiLookAndFeel::getPopupMenuFont()
{
    return font (14.0f);
}

void NagiLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                                        float startAngle, float endAngle, juce::Slider&)
{
    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();
    const float r = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float track = juce::jmax (2.0f, r * 0.12f);

    g.setColour (theme::control);
    g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);

    const float arcR = r - track;
    juce::Path bg;
    bg.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
    g.setColour (theme::grid);
    g.strokePath (bg, juce::PathStrokeType (track, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // 出力ゲインは 0 dB を真上にして、そこから値までを塗る
    const float centre = (startAngle + endAngle) * 0.5f;
    const float angle = startAngle + sliderPos * (endAngle - startAngle);
    juce::Path value;
    value.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, juce::jmin (centre, angle), juce::jmax (centre, angle), true);
    g.setColour (theme::accent);
    g.strokePath (value, juce::PathStrokeType (track, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const auto tip = c.getPointOnCircumference (r * 0.62f, angle);
    g.setColour (theme::ink);
    g.drawLine ({c.getPointOnCircumference (r * 0.15f, angle), tip}, track);
}

// ---- 選択肢の部品 ----

SegmentedControl::SegmentedControl (juce::StringArray l) : labels (std::move (l)) {}

void SegmentedControl::setSelected (int index)
{
    if (index != selectedIndex)
    {
        selectedIndex = index;
        repaint();
    }
}

void SegmentedControl::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    const float h = b.getHeight();
    g.setColour (theme::control);
    g.fillRoundedRectangle (b, h * 0.5f);
    const float w = b.getWidth() / labels.size();
    for (int i = 0; i < labels.size(); ++i)
    {
        const auto cell = juce::Rectangle<float> (b.getX() + w * i, b.getY(), w, h);
        if (i == selectedIndex)
        {
            g.setColour (theme::accent);
            g.fillRoundedRectangle (cell.reduced (h * 0.09f), (h - h * 0.18f) * 0.5f);
        }
        g.setColour (i == selectedIndex ? theme::accentInk : theme::dim);
        g.setFont (font (h * 0.42f));
        g.drawText (labels[i], cell, juce::Justification::centred);
    }
}

void SegmentedControl::mouseDown (const juce::MouseEvent& e)
{
    const int i = juce::jlimit (0, labels.size() - 1, static_cast<int> (e.position.x / getWidth() * labels.size()));
    if (i != selectedIndex)
    {
        setSelected (i);
        if (onChange)
            onChange (i);
    }
}

ToggleChip::ToggleChip (juce::String t) : text (std::move (t)) {}

void ToggleChip::setOn (bool v)
{
    if (v != on)
    {
        on = v;
        repaint();
    }
}

void ToggleChip::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    const float h = b.getHeight();
    g.setColour (theme::control);
    g.fillRoundedRectangle (b, h * 0.5f);
    const auto dot = juce::Point<float> (b.getX() + h * 0.55f, b.getCentreY());
    g.setColour (on ? theme::accent : theme::dim);
    g.drawEllipse (dot.x - h * 0.17f, dot.y - h * 0.17f, h * 0.34f, h * 0.34f, juce::jmax (1.0f, h * 0.06f));
    if (on)
        g.fillEllipse (dot.x - h * 0.08f, dot.y - h * 0.08f, h * 0.16f, h * 0.16f);
    g.setColour (on ? theme::ink : theme::dim);
    g.setFont (font (h * 0.42f));
    g.drawText (text, b.withTrimmedLeft (h * 0.95f), juce::Justification::centredLeft);
}

void ToggleChip::mouseDown (const juce::MouseEvent&)
{
    setOn (!on);
    if (onChange)
        onChange (on);
}

} // namespace nagi

// ---- エディター ----

using namespace nagi;

NagiEqEditor::NagiEqEditor (NagiEqProcessor& p)
    : AudioProcessorEditor (p), nagiProcessor (p), outputGainAttachment (p.parameters, outputGainId, outputGain),
      graph (p)
{
    setLookAndFeel (&lookAndFeel);

    analyzerMode.onChange = [this] (int i) { setUiState (ui_state::analyzerMode, i); };
    rangeControl.onChange = [this] (int i) { setUiState (ui_state::rangeIndex, i); };
    peakHold.onChange = [this] (bool on)
    {
        setUiState (ui_state::peakHold, on);
        if (!on)
            graph.resetPeaks();
    };
    outputGain.setDoubleClickReturnValue (true, 0.0);
    outputGain.onValueChange = [this] { repaint(); };

    addAndMakeVisible (analyzerMode);
    addAndMakeVisible (rangeControl);
    addAndMakeVisible (peakHold);
    addAndMakeVisible (outputGain);
    addAndMakeVisible (graph);
    timerCallback();

    // setResizeLimits はその場でエディターを最小の大きさにし、resized() が呼ばれる。
    // 保存してある大きさを上書きしないよう、先に読んでおき、作り終えるまでは保存しない
    const auto& state = nagiProcessor.parameters.state;
    const int savedWidth =
        juce::jlimit (minWidth, maxWidth, static_cast<int> (state.getProperty (ui_state::width, defaultWidth)));
    const int savedHeight =
        juce::jlimit (minHeight, maxHeight, static_cast<int> (state.getProperty (ui_state::height, defaultHeight)));
    setResizable (true, true);
    setResizeLimits (minWidth, minHeight, maxWidth, maxHeight);
    setSize (savedWidth, savedHeight);
    constructed = true;

    startTimerHz (10);
}

NagiEqEditor::~NagiEqEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void NagiEqEditor::setUiState (const juce::Identifier& id, const juce::var& v)
{
    nagiProcessor.parameters.state.setProperty (id, v, nullptr);
    graph.repaint();
}

void NagiEqEditor::timerCallback()
{
    // プリセットやセッションを読んで状態が置き換わったときに、表示の設定を合わせる
    const auto& state = nagiProcessor.parameters.state;
    analyzerMode.setSelected (juce::jlimit (
        0, 2, static_cast<int> (state.getProperty (ui_state::analyzerMode, static_cast<int> (AnalyzerMode::both)))));
    rangeControl.setSelected (juce::jlimit (0, 2, static_cast<int> (state.getProperty (ui_state::rangeIndex, 0))));
    peakHold.setOn (static_cast<bool> (state.getProperty (ui_state::peakHold, true)));
}

float NagiEqEditor::scale() const
{
    return scaleFor (*this);
}

void NagiEqEditor::paint (juce::Graphics& g)
{
    const float s = scale();
    g.fillAll (theme::background);

    // ロゴ
    {
        const float size = 26.0f * s;
        const auto box = juce::Rectangle<float> (16.0f * s, 15.0f * s, size, size);
        auto symbol = theme::symbolPath();
        symbol.applyTransform (juce::AffineTransform::scale (size / 256.0f).translated (box.getX(), box.getY()));
        g.setColour (theme::ink);
        g.strokePath (symbol, juce::PathStrokeType (theme::symbolStroke * size / 256.0f, juce::PathStrokeType::curved,
                                                    juce::PathStrokeType::rounded));

        const float capHeight = 11.0f * s;
        auto word = theme::wordmarkPath();
        word.applyTransform (juce::AffineTransform::scale (capHeight / 100.0f)
                                 .translated (box.getRight() + 12.0f * s, box.getCentreY() - capHeight * 0.5f));
        g.strokePath (word, juce::PathStrokeType (juce::jmax (1.0f, theme::wordmarkStroke * capHeight / 100.0f) * 1.4f,
                                                  juce::PathStrokeType::mitered, juce::PathStrokeType::square));
    }

    // 操作の見出し
    g.setColour (theme::dim);
    g.setFont (font (9.5f * s));
    const auto labelLeftOf = [&] (const juce::Component& c, const juce::String& text)
    {
        g.drawText (text,
                    juce::Rectangle<float> (c.getX() - 70.0f * s, static_cast<float> (c.getY()), 64.0f * s,
                                            static_cast<float> (c.getHeight())),
                    juce::Justification::centredRight);
    };
    labelLeftOf (analyzerMode, "ANALYZER");
    labelLeftOf (rangeControl, "RANGE");

    const auto knob = outputGain.getBounds().toFloat();
    g.drawText ("OUT",
                juce::Rectangle<float> (knob.getRight() + 6.0f * s, knob.getY() + 2.0f * s, 40.0f * s, 12.0f * s),
                juce::Justification::centredLeft);
    g.setColour (theme::ink);
    g.setFont (font (11.0f * s));
    const auto v = outputGain.getValue();
    g.drawText ((v > 0.05 ? "+" : "") + juce::String (v, 1),
                juce::Rectangle<float> (knob.getRight() + 6.0f * s, knob.getCentreY(), 40.0f * s, 14.0f * s),
                juce::Justification::centredLeft);
}

void NagiEqEditor::resized()
{
    if (constructed)
    {
        auto& state = nagiProcessor.parameters.state;
        state.setProperty (ui_state::width, getWidth(), nullptr);
        state.setProperty (ui_state::height, getHeight(), nullptr);
    }

    const float s = scale();
    const auto px = [s] (float v) { return juce::roundToInt (v * s); };
    const int headerH = px (56);
    const int ctrlH = px (24);
    const int ctrlY = (headerH - ctrlH) / 2;

    int right = getWidth() - px (16);
    const int knob = px (36);
    right -= px (34);
    outputGain.setBounds (right - knob, (headerH - knob) / 2, knob, knob);
    right -= knob + px (18);
    peakHold.setBounds (right - px (92), ctrlY, px (92), ctrlH);
    right -= px (92) + px (16);
    rangeControl.setBounds (right - px (120), ctrlY, px (120), ctrlH);
    right -= px (120) + px (16) + px (44);
    analyzerMode.setBounds (right - px (138), ctrlY, px (138), ctrlH);

    graph.setBounds (px (16), headerH, getWidth() - px (32), getHeight() - headerH - px (10));
}
