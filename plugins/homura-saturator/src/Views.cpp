#include "Views.h"

#include "Theme.h"

#include <skp/dsp/saturation.h>

#include <cmath>

namespace homura
{

namespace sat = skp::dsp::saturation;

float scaleOf (const juce::Component& c)
{
    // エディターの幅から求める。一番外の部品は、VST3 でホストが表示の倍率 (Windows の 150% など) を掛けると
    // その倍率ぶん広くなり、エディターの中ではすでに倍率が掛かっているので、文字や線が二重に大きくなる
    const juce::Component* editor = c.findParentComponentOfClass<juce::AudioProcessorEditor>();
    if (editor == nullptr)
        editor = c.getTopLevelComponent();
    return editor != nullptr ? juce::jmax (0.5f, editor->getWidth() / theme::designWidth) : 1.0f;
}

namespace
{
void fillPanel (juce::Graphics& g, juce::Rectangle<float> b, float s)
{
    g.setColour (theme::panel);
    g.fillRoundedRectangle (b, 10.0f * s);
}

/** 光る点 (琥珀の輪を何重かに重ねて、にじみを描く) */
void drawGlowDot (juce::Graphics& g, juce::Point<float> p, float r)
{
    for (int i = 4; i >= 1; --i)
    {
        const float rr = r * (1.0f + 0.6f * static_cast<float> (i));
        g.setColour (theme::accent.withAlpha (0.08f));
        g.fillEllipse (p.x - rr, p.y - rr, rr * 2, rr * 2);
    }
    g.setColour (theme::accentLight);
    g.fillEllipse (p.x - r, p.y - r, r * 2, r * 2);
}
} // namespace

// ---- ノブ ----

Knob::Knob (juce::String l, Style st)
    : juce::Slider (juce::Slider::RotaryVerticalDrag, juce::Slider::NoTextBox), label (std::move (l)), style (st)
{
    setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    // スクリーンリーダーは Component のタイトルを読み上げる (ラベルは自分で描くので、タイトルにも入れる)
    setTitle (label);
    // 値を変える操作は上下のドラッグだけにする (KOWANE の #33 とそろえる)。ホイールと、修飾キーで速度モードに
    // 切り替える操作を止める。ダブルクリック / Alt+クリックで初期値に戻す操作は、SliderAttachment が有効にするので、
    // エディターで付けたあとに止める
    setScrollWheelEnabled (false);
    setVelocityModeParameters (1.0, 1, 0.0, false);
}

void Knob::paint (juce::Graphics& g)
{
    const float s = scaleOf (*this);
    const auto b = getLocalBounds().toFloat();
    const float r = ringRadius;
    const float track = r * 0.16f;
    const juce::Point<float> c (b.getCentreX(), track * 0.5f + r + 1.0f);
    const auto rotary = getRotaryParameters();
    const float a0 = rotary.startAngleRadians, a1 = rotary.endAngleRadians;
    const float pos = static_cast<float> (valueToProportionOfLength (getValue()));
    const float angle = a0 + pos * (a1 - a0);

    const auto stroke = juce::PathStrokeType (track, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    juce::Path bg;
    bg.addCentredArc (c.x, c.y, r, r, 0.0f, a0, a1, true);
    g.setColour (theme::line);
    g.strokePath (bg, stroke);

    juce::Path value;
    if (style == Style::fromStart)
    {
        value.addCentredArc (c.x, c.y, r, r, 0.0f, a0, angle, true);
        g.setColour (theme::accent);
    }
    else
    {
        const float mid = 0.5f * (a0 + a1);
        if (std::abs (angle - mid) > 0.01f)
            value.addCentredArc (c.x, c.y, r, r, 0.0f, juce::jmin (mid, angle), juce::jmax (mid, angle), true);
        g.setColour (theme::ink);
    }
    g.strokePath (value, stroke);

    g.setColour (theme::panel);
    g.fillEllipse (c.x - r * 0.74f, c.y - r * 0.74f, r * 1.48f, r * 1.48f);
    g.setColour (theme::ink);
    g.drawLine ({c.getPointOnCircumference (r * 0.3f, angle), c.getPointOnCircumference (r * 0.62f, angle)}, r * 0.07f);

    // 輪の両端の下の小さな文字 (ANALOG / TUBE)
    if (startLabel.isNotEmpty() || endLabel.isNotEmpty())
    {
        g.setColour (theme::dim);
        g.setFont (theme::font (10.0f * s, 0.08f));
        const float y = c.y + r * 0.86f, w = 60.0f * s, h = 14.0f * s;
        g.drawText (startLabel, juce::Rectangle<float> (c.x - r * 0.62f - w, y, w, h), juce::Justification::centredRight);
        g.drawText (endLabel, juce::Rectangle<float> (c.x + r * 0.62f, y, w, h), juce::Justification::centredLeft);
    }

    float y = c.y + r + track + 8.0f * s;
    g.setColour (theme::dim);
    g.setFont (theme::font (11.0f * s, 0.12f));
    g.drawText (label, juce::Rectangle<float> (b.getX(), y, b.getWidth(), 14.0f * s), juce::Justification::centred);
    y += 15.0f * s;
    g.setColour (theme::ink);
    g.setFont (theme::font (12.5f * s, 0.0f, true));
    g.drawText (valueText ? valueText (getValue()) : getTextFromValue (getValue()),
                juce::Rectangle<float> (b.getX(), y, b.getWidth(), 16.0f * s), juce::Justification::centred);
}

// ---- LINK ----

LinkButton::LinkButton() : juce::Button ("LINK")
{
    setClickingTogglesState (true);
}

void LinkButton::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto b = getLocalBounds().toFloat().reduced (1.0f);
    const float h = b.getHeight();
    const bool on = getToggleState();
    g.setColour (on ? theme::accent.brighter (highlighted ? 0.1f : 0.0f) : theme::panel.brighter (highlighted ? 0.15f : 0.0f));
    g.fillRoundedRectangle (b, h * 0.5f);
    if (! on)
    {
        g.setColour (theme::line);
        g.drawRoundedRectangle (b, h * 0.5f, 1.5f);
    }
    g.setColour (on ? theme::background : theme::dim);
    g.setFont (theme::font (h * 0.46f, 0.08f, true));
    g.drawText (getButtonText(), b, juce::Justification::centred);
}

// ---- 曲線 ----

void CurveView::paint (juce::Graphics& g)
{
    const float s = scaleOf (*this);
    const auto b = getLocalBounds().toFloat();
    fillPanel (g, b, s);

    const float m = b.getWidth() * 0.08f;
    const auto plot = b.reduced (m);
    const auto xOf = [&] (double v) { return plot.getX() + static_cast<float> ((v + 1.0) * 0.5) * plot.getWidth(); };
    const auto yOf = [&] (double v)
    { return plot.getBottom() - static_cast<float> ((juce::jlimit (-1.0, 1.0, v) + 1.0) * 0.5) * plot.getHeight(); };
    const auto out = [&] (double u) { return sat::shape (readout.drive * u, readout.character) * readout.postGain; };

    // 歪まないときの線 (点線)
    {
        juce::Path diag;
        diag.startNewSubPath (xOf (-1.0), yOf (-1.0));
        diag.lineTo (xOf (1.0), yOf (1.0));
        juce::Path dashed;
        const float dash[] = {4.0f * s, 4.0f * s};
        juce::PathStrokeType (1.0f * s).createDashedStroke (dashed, diag, dash, 2);
        g.setColour (theme::line);
        g.fillPath (dashed);
    }

    // 今の入力のピークの範囲
    const double p = juce::jlimit (0.0, 1.0, static_cast<double> (readout.peak));
    if (p > 0.0)
    {
        g.setColour (theme::accent.withAlpha (0.18f));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xOf (-p), plot.getY(), xOf (p), plot.getBottom()));
    }

    juce::Path curve;
    constexpr int n = 120;
    for (int i = 0; i <= n; ++i)
    {
        const double u = -1.0 + 2.0 * i / n;
        const juce::Point<float> pt (xOf (u), yOf (out (u)));
        if (i == 0)
            curve.startNewSubPath (pt);
        else
            curve.lineTo (pt);
    }
    g.setColour (theme::accent);
    g.strokePath (curve, juce::PathStrokeType (2.4f * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // 曲線の上の今の位置 (正と負の頭。Tube では高さが違う)
    if (p > 1.0e-4)
        for (const double u : {p, -p})
            drawGlowDot (g, {xOf (u), yOf (out (u))}, 4.5f * s);

    g.setColour (theme::dim);
    g.setFont (theme::font (10.5f * s, 0.08f));
    g.drawText ("IN", juce::Rectangle<float> (plot.getX(), b.getBottom() - m, 60.0f * s, m), juce::Justification::centredLeft);
    {
        juce::Graphics::ScopedSaveState save (g);
        g.addTransform (juce::AffineTransform::rotation (-juce::MathConstants<float>::halfPi, b.getX() + m * 0.5f, plot.getBottom()));
        g.drawText ("OUT", juce::Rectangle<float> (b.getX() + m * 0.5f, plot.getBottom() - m * 0.5f, 60.0f * s, m),
                    juce::Justification::centredLeft);
    }
}

// ---- スペクトル ----

SpectrumView::SpectrumView (const skp::core::SignalTap<HomuraSaturatorProcessor::numTapStreams>& t)
    : tap (t),
      // 1/6 オクターブで平均し、細かい揺れを抑えて、生まれた成分の広がりを読みやすくする
      inputAnalyzer (1.0 / 6.0, 0.8), outputAnalyzer (1.0 / 6.0, 0.8), addedAnalyzer (1.0 / 6.0, 0.8),
      inBuf (static_cast<size_t> (skp::core::SpectrumAnalyzer::fftSize)),
      outBuf (static_cast<size_t> (skp::core::SpectrumAnalyzer::fftSize)),
      addedBuf (static_cast<size_t> (skp::core::SpectrumAnalyzer::fftSize))
{
    setInterceptsMouseClicks (false, false);
}

void SpectrumView::resized()
{
    plot = getLocalBounds().toFloat();
    if (analyzerRate > 0.0)
        updateFrequencies (analyzerRate);
}

void SpectrumView::updateFrequencies (double sampleRate)
{
    // 3 px に 1 点。ナイキストより上は描かない
    const int n = juce::jmax (16, getWidth() / 3);
    const float top = juce::jmin (maxHz, static_cast<float> (sampleRate * 0.5 * 0.98));
    std::vector<float> f (static_cast<size_t> (n));
    for (int i = 0; i < n; ++i)
        f[static_cast<size_t> (i)] = minHz * std::pow (top / minHz, static_cast<float> (i) / static_cast<float> (n - 1));
    freqs = f;
    inputAnalyzer.setDisplayFrequencies (f, sampleRate);
    outputAnalyzer.setDisplayFrequencies (f, sampleRate);
    addedAnalyzer.setDisplayFrequencies (std::move (f), sampleRate);
    analyzerRate = sampleRate;
}

void SpectrumView::update (double sampleRate)
{
    if (! juce::exactlyEqual (sampleRate, analyzerRate) || freqs.empty())
        updateFrequencies (sampleRate);

    const auto w = tap.written();
    if (w == lastWritten)
        return;
    lastWritten = w;

    // 入力と出力を同じ時刻で読む
    constexpr int n = skp::core::SpectrumAnalyzer::fftSize;
    tap.readAt (w, HomuraSaturatorProcessor::tapInput, inBuf.data(), n);
    tap.readAt (w, HomuraSaturatorProcessor::tapOutput, outBuf.data(), n);

    // 出力のうち、入力を音量だけ変えたもので説明できる分 (最小二乗のゲイン k) を引いた残りが、歪みで生まれた成分
    double xy = 0.0, xx = 0.0;
    for (int i = 0; i < n; ++i)
    {
        xy += static_cast<double> (outBuf[static_cast<size_t> (i)]) * inBuf[static_cast<size_t> (i)];
        xx += static_cast<double> (inBuf[static_cast<size_t> (i)]) * inBuf[static_cast<size_t> (i)];
    }
    const float k = xx > 0.0 ? static_cast<float> (xy / xx) : 0.0f;
    for (int i = 0; i < n; ++i)
        addedBuf[static_cast<size_t> (i)] = outBuf[static_cast<size_t> (i)] - k * inBuf[static_cast<size_t> (i)];

    inputAnalyzer.analyse (inBuf.data());
    outputAnalyzer.analyse (outBuf.data());
    addedAnalyzer.analyse (addedBuf.data());
    repaint();
}

float SpectrumView::xFor (float hz) const
{
    return plot.getX() + plot.getWidth() * std::log (hz / minHz) / std::log (maxHz / minHz);
}

float SpectrumView::yFor (float db) const
{
    const float t = (juce::jlimit (bottomDb, topDb, db) - bottomDb) / (topDb - bottomDb);
    return plot.getBottom() - t * plot.getHeight();
}

void SpectrumView::paint (juce::Graphics& g)
{
    const float s = scaleOf (*this);
    fillPanel (g, getLocalBounds().toFloat(), s);
    juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (getLocalBounds());

    g.setFont (theme::font (10.0f * s));
    for (const float f : {50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f})
    {
        const float x = xFor (f);
        g.setColour (theme::line);
        g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
        g.setColour (theme::dim);
        const auto text = f >= 1000.0f ? juce::String (juce::roundToInt (f / 1000.0f)) + "k" : juce::String (juce::roundToInt (f));
        g.drawText (text, juce::Rectangle<float> (x - 20.0f * s, plot.getBottom() - 16.0f * s, 40.0f * s, 14.0f * s),
                    juce::Justification::centred);
    }

    const auto line = [&] (const std::vector<float>& db)
    {
        juce::Path p;
        for (size_t i = 0; i < freqs.size() && i < db.size(); ++i)
        {
            const juce::Point<float> pt (xFor (freqs[i]), yFor (db[i]));
            if (i == 0)
                p.startNewSubPath (pt);
            else
                p.lineTo (pt);
        }
        return p;
    };

    if (! freqs.empty() && addedAnalyzer.levels().size() == freqs.size())
    {
        // 歪みで生まれた成分 (下から塗る)
        auto area = line (addedAnalyzer.levels());
        area.lineTo (xFor (freqs.back()), plot.getBottom());
        area.lineTo (xFor (freqs.front()), plot.getBottom());
        area.closeSubPath();
        g.setColour (theme::accent.withAlpha (0.45f));
        g.fillPath (area);

        g.setColour (theme::ink.withAlpha (0.5f));
        g.strokePath (line (inputAnalyzer.levels()), juce::PathStrokeType (1.3f * s));
        g.setColour (theme::accent);
        g.strokePath (line (outputAnalyzer.levels()),
                      juce::PathStrokeType (2.2f * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // 凡例
    g.setFont (theme::font (11.5f * s, 0.08f));
    float x = plot.getX() + 12.0f * s;
    const float y = plot.getY() + 8.0f * s, h = 16.0f * s;
    const auto legend = [&] (const juce::String& text, juce::Colour c)
    {
        g.setColour (c);
        const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), text) + 14.0f * s;
        g.drawText (text, juce::Rectangle<float> (x, y, w, h), juce::Justification::centredLeft);
        x += w;
    };
    legend ("IN", theme::dim);
    legend ("OUT", theme::accent);
    legend ("ADDED", theme::accent.withAlpha (0.8f));
}

// ---- 倍音 ----

void HarmonicsView::paint (juce::Graphics& g)
{
    const float s = scaleOf (*this);
    const auto b = getLocalBounds().toFloat();
    fillPanel (g, b, s);

    g.setColour (theme::dim);
    g.setFont (theme::font (10.5f * s, 0.08f));
    g.drawText ("HARMONICS", juce::Rectangle<float> (b.getX() + 10.0f * s, b.getY() + 6.0f * s, 120.0f * s, 14.0f * s),
                juce::Justification::centredLeft);

    const auto db = sat::harmonicsDb (readout.peak, readout.drive, readout.character);
    constexpr int bars = sat::maxHarmonic - 1; // 2–6 倍
    const float top = b.getY() + 26.0f * s, bottom = b.getBottom() - 22.0f * s;
    const float slot = b.getWidth() / static_cast<float> (bars + 1);
    for (int k = 1; k <= bars; ++k)
    {
        const float cx = b.getX() + slot * (static_cast<float> (k) - 0.5f) + slot * 0.5f;
        const float w = slot * 0.5f;
        const bool hasSignal = readout.peak > 1.0e-4f;
        const float v = hasSignal ? static_cast<float> (db[static_cast<size_t> (k)]) : bottomDb;
        const float t = juce::jlimit (0.0f, 1.0f, (v - bottomDb) / -bottomDb);
        const float h = juce::jmax (2.0f * s, (bottom - top) * t);
        // 偶数倍音 (2・4・6 倍) は淡い琥珀、奇数倍音は琥珀。Analog は奇数だけ、Tube は偶数も伸びる
        g.setColour ((k + 1) % 2 == 0 ? theme::accentLight : theme::accent);
        g.fillRoundedRectangle (juce::Rectangle<float> (cx - w * 0.5f, bottom - h, w, h), 3.0f * s);
        g.setColour (theme::dim);
        g.drawText (juce::String (k + 1) + "x", juce::Rectangle<float> (cx - slot * 0.5f, bottom + 4.0f * s, slot, 14.0f * s),
                    juce::Justification::centred);
    }
}

} // namespace homura
