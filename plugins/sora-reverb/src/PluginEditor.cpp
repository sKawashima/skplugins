#include "PluginEditor.h"

#include "Parameters.h"
#include "Weathers.h"

namespace
{
using namespace sora;

// 配置 (設計の座標 900 × 580。Issue #48 の画面の案と同じ)
constexpr float topH = 62.0f;
constexpr float listW = 170.0f;
constexpr float sideW = 290.0f;
constexpr float midX = listW, midW = theme::designWidth - listW - sideW;
constexpr float sideX = theme::designWidth - sideW;
constexpr float sidePadX = 14.0f, sidePadY = 12.0f;
constexpr float listRowH = 25.0f;
constexpr float mixSize = 180.0f, xSize = 120.0f, bigGap = 18.0f;
/** 大きいつまみの中心の高さ (真ん中の列の、下の 80 を除いた範囲の中央) */
constexpr float bigCentreY = topH + (theme::designHeight - topH - 80.0f) * 0.5f;
constexpr float smallKnobH = 83.0f;

juce::String percent (double v) { return juce::String (juce::roundToInt (v)) + "%"; }

juce::String knobValueText (int k, double v)
{
    const float f = static_cast<float> (v);
    switch (k)
    {
        case param::predelay: return juce::String (juce::roundToInt (f)) + " ms";
        case param::decay: return juce::String (f, 1) + " s";
        case param::lowCut: return f <= param::lowCutOffHz ? juce::String ("Off") : juce::String (juce::roundToInt (f)) + " Hz";
        case param::highCut:
            return f >= param::highCutOffHz ? juce::String ("Off") : juce::String (f / 1000.0f, 1) + " kHz";
        default: return percent (v);
    }
}
} // namespace

SoraReverbEditor::SoraReverbEditor (SoraReverbProcessor& p)
    : AudioProcessorEditor (p),
      owner (p),
      characterRow (*p.parameters.getParameter (param::character), colours),
      shapeRow (*p.parameters.getParameter (param::shape), colours)
{
    updateColours();

    weatherViewport.setViewedComponent (&weatherList, false);
    weatherViewport.setScrollBarsShown (true, false);
    weatherViewport.setScrollBarThickness (6);
    addAndMakeVisible (weatherViewport);
    weatherList.onPick = [this] (int i)
    {
        owner.applyWeather (i);
        timerCallback();
    };

    auto attach = [this] (Knob& k, const char* id)
    {
        addAndMakeVisible (k);
        sliderAttachments.push_back (std::make_unique<SliderAttachment> (owner.parameters, id, k));
        // SliderAttachment はダブルクリックで初期値に戻す操作を有効にするので、付けたあとで止める
        k.setDoubleClickReturnValue (false, 0.0);
    };
    mixKnob.valueText = percent;
    xKnob.valueText = percent;
    attach (mixKnob, param::mix);
    attach (xKnob, param::x);

    addAndMakeVisible (characterRow);
    addAndMakeVisible (shapeRow);
    addAndMakeVisible (freezeButton);
    addAndMakeVisible (syncButton);
    freezeAttachment = std::make_unique<ButtonAttachment> (owner.parameters, param::freeze, freezeButton);
    syncAttachment = std::make_unique<ButtonAttachment> (owner.parameters, param::predelaySync, syncButton);

    for (int k = 0; k < param::numKnobs; ++k)
    {
        auto knob = std::make_unique<Knob> (param::knobs[static_cast<size_t> (k)].name, Knob::Size::small, colours);
        knob->valueText = [k] (double v) { return knobValueText (k, v); };
        if (k == param::predelay)
            addAndMakeVisible (*knob);
        else
            attach (*knob, param::knobs[static_cast<size_t> (k)].id);
        knobs[static_cast<size_t> (k)] = std::move (knob);
    }
    attachPredelay (owner.parameters.getRawParameterValue (param::predelaySync)->load() > 0.5f);

    // 縦横比を保って拡縮する。setResizeLimits は今の大きさを収め直すので、先に保存済みの大きさを読んでおく
    const auto saved = owner.getEditorSize();
    constexpr double aspect = theme::designWidth / theme::designHeight;
    setResizable (true, true);
    setResizeLimits (SoraReverbProcessor::minEditorWidth, juce::roundToInt (SoraReverbProcessor::minEditorWidth / aspect),
                     SoraReverbProcessor::maxEditorWidth, juce::roundToInt (SoraReverbProcessor::maxEditorWidth / aspect));
    getConstrainer()->setFixedAspectRatio (aspect);
    const int width = juce::jlimit (SoraReverbProcessor::minEditorWidth, SoraReverbProcessor::maxEditorWidth, saved.x);
    setSize (width, juce::roundToInt (width / aspect));
    constructed = true;

    timerCallback();
    // 最初は選んでいる天気が見える位置まで一覧を送る
    weatherViewport.setViewPosition (
        0, juce::jmax (0, juce::roundToInt (weatherList.getRowHeight() * static_cast<float> (owner.getWeather()))
                              - weatherViewport.getHeight() / 2));
    startTimerHz (30);
}

SoraReverbEditor::~SoraReverbEditor()
{
    stopTimer();
}

juce::Rectangle<int> SoraReverbEditor::scaled (float x, float y, float w, float h) const
{
    const float s = static_cast<float> (getWidth()) / theme::designWidth;
    return juce::Rectangle<float> (x * s, y * s, w * s, h * s).toNearestInt();
}

void SoraReverbEditor::updateColours()
{
    const int w = owner.getWeather();
    const auto& palette = weathers[static_cast<size_t> (w >= 0 ? w : findWeather (initialWeatherName))].palette;
    colours = theme::coloursFor (palette);
    weatherViewport.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, colours.line);
    weatherViewport.getVerticalScrollBar().setColour (juce::ScrollBar::trackColourId, juce::Colours::transparentBlack);
}

void SoraReverbEditor::attachPredelay (bool sync)
{
    auto& knob = *knobs[param::predelay];
    predelayAttachment.reset();
    predelaySynced = sync;
    if (sync)
    {
        // Sync のあいだは、同じつまみで音符を選ぶ。X は音符に上乗せしない (Issue #48)
        knob.valueText = [] (double v)
        {
            const int i = juce::jlimit (0, static_cast<int> (param::notes.size()) - 1, juce::roundToInt (v));
            return juce::String (param::notes[static_cast<size_t> (i)].label);
        };
        predelayAttachment = std::make_unique<SliderAttachment> (owner.parameters, param::predelayNote, knob);
    }
    else
    {
        knob.valueText = [] (double v) { return knobValueText (param::predelay, v); };
        predelayAttachment = std::make_unique<SliderAttachment> (owner.parameters, param::knobs[param::predelay].id, knob);
    }
    knob.setDoubleClickReturnValue (false, 0.0);
    knob.repaint();
}

void SoraReverbEditor::timerCallback()
{
    const int w = owner.getWeather();
    const bool modified = owner.isWeatherModified();
    if (w != shownWeather || modified != shownModified)
    {
        const bool colourChanged = w != shownWeather;
        shownWeather = w;
        shownModified = modified;
        if (colourChanged)
        {
            updateColours();
            weatherList.setSelected (w);
            repaint();
        }
        else
            repaint (scaled (sideX - 260.0f, 0.0f, 260.0f + sideW, topH));
    }

    const bool sync = owner.parameters.getRawParameterValue (param::predelaySync)->load() > 0.5f;
    if (sync != predelaySynced)
        attachPredelay (sync);

    for (int k = 0; k < param::numKnobs; ++k)
    {
        auto& knob = *knobs[static_cast<size_t> (k)];
        const float e = (k == param::predelay && sync) ? -1.0f : param::toProportion (k, owner.getEffectiveKnob (k));
        if (std::abs (e - knob.effectiveProportion) > 1.0e-4f)
        {
            knob.effectiveProportion = e;
            knob.repaint();
        }
    }
    // 上の帯の Character・Shape の文字と、尾の絵
    repaint (scaled (sideX - 260.0f, 0.0f, 260.0f + sideW, topH));
    repaint (scaled (midX, theme::designHeight - 150.0f, midW, 150.0f));
}

void SoraReverbEditor::paint (juce::Graphics& g)
{
    const float s = static_cast<float> (getWidth()) / theme::designWidth;
    const auto bounds = getLocalBounds().toFloat();

    // 背景の空 (画面の案: 上の少し右から広がる放射状のグラデーション)
    {
        juce::ColourGradient sky (colours.skyTop, bounds.getWidth() * 0.55f, 0.0f, colours.skyBottom, bounds.getWidth() * 0.55f,
                                  bounds.getHeight() * 0.95f * 0.72f, true);
        g.setGradientFill (sky);
        g.fillAll();
    }

    // 左の列の地と、区切りの線
    g.setColour (colours.panel);
    g.fillRect (scaled (0.0f, topH, listW, theme::designHeight - topH));
    g.setColour (colours.line);
    g.fillRect (scaled (0.0f, topH - 1.0f, theme::designWidth, 1.0f).withHeight (juce::jmax (1, juce::roundToInt (s))));
    g.fillRect (scaled (listW - 1.0f, topH, 1.0f, theme::designHeight - topH).withWidth (juce::jmax (1, juce::roundToInt (s))));
    g.fillRect (scaled (sideX, topH, 1.0f, theme::designHeight - topH).withWidth (juce::jmax (1, juce::roundToInt (s))));

    // ロゴ (印 + SORA + REVERB)。assets/sora-reverb-logo.svg (350 × 120) を高さ 34 に
    {
        const float lx = 18.0f, ly = 14.0f, unit = 34.0f / 120.0f;
        auto symbol = theme::symbolPath();
        const float sym = 0.46875f * unit * s;
        symbol.applyTransform (juce::AffineTransform::scale (sym).translated (lx * s, ly * s));
        g.setColour (theme::ink);
        g.strokePath (symbol, juce::PathStrokeType (theme::symbolStroke * sym, juce::PathStrokeType::curved,
                                                    juce::PathStrokeType::rounded));
        auto sora = theme::soraPath();
        const float k = 0.4f * unit * s;
        sora.applyTransform (juce::AffineTransform::scale (k).translated ((lx + 150.0f * unit) * s, (ly + 30.0f * unit) * s));
        g.strokePath (sora, juce::PathStrokeType (theme::soraStroke * k, juce::PathStrokeType::mitered,
                                                  juce::PathStrokeType::square));
        auto reverb = theme::reverbPath();
        const float v = 0.36f * k;
        reverb.applyTransform (
            juce::AffineTransform::scale (v).translated ((lx + 150.0f * unit) * s, (ly + (30.0f + 132.0f * 0.4f) * unit) * s));
        g.strokePath (reverb, juce::PathStrokeType (theme::reverbStroke * v, juce::PathStrokeType::mitered,
                                                    juce::PathStrokeType::square));
    }

    // 今の天気 (右寄せ)。いじったあとは名前に「 *」を付ける
    {
        const int w = owner.getWeather();
        const int ci = juce::jlimit (0, 2, juce::roundToInt (owner.parameters.getRawParameterValue (param::character)->load()));
        const int si = juce::jlimit (0, 2, juce::roundToInt (owner.parameters.getRawParameterValue (param::shape)->load()));
        juce::String name = w >= 0 ? juce::String (weathers[static_cast<size_t> (w)].name) : juce::String ("Custom");
        if (shownModified)
            name << " *";
        const juce::String meaning = w >= 0 ? juce::String (weathers[static_cast<size_t> (w)].meaning) : juce::String();
        juce::String detail;
        if (meaning.isNotEmpty())
            detail << meaning << juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 "));
        detail << param::characterNames[static_cast<size_t> (ci)] << juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 "))
               << param::shapeNames[static_cast<size_t> (si)];
        const auto area = scaled (theme::designWidth - 18.0f - 420.0f, 12.0f, 420.0f, 40.0f).toFloat();
        g.setColour (theme::ink);
        g.setFont (theme::font (16.0f * s, true));
        g.drawText (name, area.withHeight (21.0f * s), juce::Justification::centredRight);
        g.setColour (colours.dim);
        g.setFont (theme::font (13.0f * s));
        g.drawText (detail, area.withTrimmedTop (21.0f * s), juce::Justification::centredRight);
    }

    // 残響の尾の絵 (画面の案と同じ式。Predelay で立ち上がりが右へ、Decay で長く、Size で高く)
    {
        const auto area = scaled (midX, theme::designHeight - 30.0f - 110.0f, midW, 110.0f).toFloat();
        const float predelayMs = predelaySynced ? 0.0f : owner.getEffectiveKnob (param::predelay);
        const float pd = 20.0f + std::min (predelayMs / 500.0f, 1.0f) * 80.0f;
        const float len = std::min (owner.getEffectiveKnob (param::decay) / 12.0f, 1.0f) * 300.0f + 40.0f;
        const float sz = owner.getEffectiveKnob (param::size);
        const float kx = area.getWidth() / 400.0f, ky = area.getHeight() / 110.0f;
        auto pt = [&] (float x, float y) { return juce::Point<float> (area.getX() + x * kx, area.getY() + y * ky); };
        juce::Path tail;
        tail.startNewSubPath (pt (0.0f, 110.0f));
        tail.lineTo (pt (pd, 110.0f));
        tail.lineTo (pt (pd + 6.0f, 110.0f - sz * 0.9f));
        tail.cubicTo (pt (pd + len * 0.35f, 110.0f - sz * 0.55f), pt (pd + len * 0.6f, 104.0f), pt (pd + len, 110.0f));
        tail.closeSubPath();
        g.setGradientFill (juce::ColourGradient (colours.accent.withAlpha (0.55f), area.getX(), 0.0f,
                                                 colours.accent.withAlpha (0.0f), area.getRight(), 0.0f, false));
        g.fillPath (tail);

        g.setColour (colours.dim);
        g.setFont (theme::font (11.0f * s));
        g.drawText ("Reverb tail", scaled (midX, theme::designHeight - 24.0f, midW, 14.0f), juce::Justification::centred);
    }

    // 右の列の見出し
    g.setColour (colours.dim);
    g.setFont (theme::font (11.0f * s));
    g.drawText ("Character", scaled (sideX + sidePadX, topH + sidePadY, 200.0f, 14.0f), juce::Justification::centredLeft);
    g.drawText ("Shape", scaled (sideX + sidePadX, topH + sidePadY + 53.0f, 200.0f, 14.0f), juce::Justification::centredLeft);
}

void SoraReverbEditor::resized()
{
    // 作っている途中の大きさ (setResizeLimits が収め直した仮の大きさ) は保存しない
    if (constructed)
        owner.setEditorSize (getWidth(), getHeight());

    const float s = static_cast<float> (getWidth()) / theme::designWidth;
    weatherViewport.setBounds (scaled (8.0f, topH + 10.0f, listW - 16.0f, theme::designHeight - topH - 20.0f));
    weatherList.setBounds (0, 0, weatherViewport.getWidth() - weatherViewport.getScrollBarThickness() - 2, weatherList.getHeight());
    weatherList.setRowHeight (listRowH * s);

    const float rowStart = midX + (midW - (mixSize + bigGap + xSize)) * 0.5f;
    mixKnob.setBounds (scaled (rowStart, bigCentreY - mixSize * 0.5f, mixSize, mixSize));
    xKnob.setBounds (scaled (rowStart + mixSize + bigGap, bigCentreY - xSize * 0.5f, xSize, xSize));

    const float x0 = sideX + sidePadX, w = sideW - sidePadX * 2.0f;
    float y = topH + sidePadY + 14.0f + 7.0f;
    characterRow.setBounds (scaled (x0, y, w, 25.0f));
    y += 25.0f + 7.0f + 14.0f + 7.0f;
    shapeRow.setBounds (scaled (x0, y, w, 25.0f));
    y += 25.0f + 7.0f;
    const float syncW = 70.0f;
    freezeButton.setBounds (scaled (x0, y, w - syncW - 6.0f, 31.0f));
    syncButton.setBounds (scaled (x0 + w - syncW, y, syncW, 31.0f));
    y += 31.0f + 7.0f + 4.0f;

    const float cellW = w / 4.0f;
    for (int k = 0; k < param::numKnobs; ++k)
    {
        const int col = k % 4, row = k / 4;
        knobs[static_cast<size_t> (k)]->setBounds (
            scaled (x0 + cellW * static_cast<float> (col), y + (smallKnobH + 4.0f) * static_cast<float> (row), cellW, smallKnobH));
    }
}
