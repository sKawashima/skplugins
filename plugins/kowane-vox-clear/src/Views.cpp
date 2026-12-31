#include "Views.h"

#include "Theme.h"

#include <cmath>

namespace kowane
{

namespace
{
/** 縦軸を -60–0 dBFS にしたときの高さの割合 (0..1) */
float levelToFraction (float linear)
{
    if (linear <= 0.0f)
        return 0.0f;
    const float db = 20.0f * std::log10 (linear);
    return juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
}

/** 描いている大きさ (設計の大きさに対する倍率) */
float scaleOf (const juce::Component& c)
{
    if (const auto* top = c.getTopLevelComponent())
        return juce::jmax (0.5f, top->getWidth() / theme::designWidth);
    return 1.0f;
}
} // namespace

// ---- ノブ ----

void KnobLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                                        float startAngle, float endAngle, juce::Slider&)
{
    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();
    const float r = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float track = juce::jmax (2.0f, r * 0.09f);

    g.setColour (theme::control);
    g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);

    juce::Path bg;
    bg.addCentredArc (c.x, c.y, r, r, 0.0f, startAngle, endAngle, true);
    g.setColour (theme::grid);
    g.strokePath (bg, juce::PathStrokeType (track));

    const float angle = startAngle + sliderPos * (endAngle - startAngle);
    juce::Path value;
    value.addCentredArc (c.x, c.y, r, r, 0.0f, startAngle, angle, true);
    g.setColour (theme::accent);
    g.strokePath (value, juce::PathStrokeType (track, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    g.setColour (theme::ink);
    g.drawLine ({c, c.getPointOnCircumference (r * 0.62f, angle)}, track * 0.85f);
}

Knob::Knob (juce::String l) : juce::Slider (juce::Slider::RotaryVerticalDrag, juce::Slider::NoTextBox), label (std::move (l))
{
    setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    // 値を変える操作は上下のドラッグだけにする (Issue #33)。ホイールと、修飾キーで速度モードに切り替える操作を止める。
    // ダブルクリック / Alt+クリックで初期値に戻す操作は、SliderAttachment が有効にするので、エディターで付けたあとに止める
    setScrollWheelEnabled (false);
    setVelocityModeParameters (1.0, 1, 0.0, false);
}

void Knob::paint (juce::Graphics& g)
{
    const float s = scaleOf (*this);
    const auto b = getLocalBounds().toFloat();
    const auto knob = juce::Rectangle<float> (knobDiameter, knobDiameter).withCentre ({b.getCentreX(), knobDiameter * 0.5f + 1.0f});
    const auto rotary = getRotaryParameters();
    getLookAndFeel().drawRotarySlider (g, juce::roundToInt (knob.getX()), juce::roundToInt (knob.getY()),
                                       juce::roundToInt (knob.getWidth()), juce::roundToInt (knob.getHeight()),
                                       static_cast<float> (valueToProportionOfLength (getValue())),
                                       rotary.startAngleRadians, rotary.endAngleRadians, *this);

    float y = knob.getBottom() + 10.0f * s;
    g.setColour (theme::dim);
    g.setFont (theme::font (11.5f * s, 0.12f));
    g.drawText (label, juce::Rectangle<float> (b.getX(), y, b.getWidth(), 14.0f * s), juce::Justification::centred);
    y += 16.0f * s;
    g.setColour (theme::ink);
    g.setFont (theme::font (15.0f * s));
    g.drawText (getTextFromValue (getValue()), juce::Rectangle<float> (b.getX(), y, b.getWidth(), 18.0f * s),
                juce::Justification::centred);
}

// ---- オン / オフ ----

PillToggle::PillToggle() : juce::Button ({})
{
    setClickingTogglesState (true);
}

void PillToggle::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto b = getLocalBounds().toFloat();
    const float h = b.getHeight();
    const bool on = getToggleState();
    g.setColour (on ? theme::accent : theme::control.brighter (highlighted ? 0.25f : 0.0f));
    g.fillRoundedRectangle (b, h * 0.5f);
    const float d = h * 0.7f;
    const float cx = on ? b.getRight() - h * 0.5f : b.getX() + h * 0.5f;
    g.setColour (on ? theme::ink : theme::dim);
    g.fillEllipse (cx - d * 0.5f, b.getCentreY() - d * 0.5f, d, d);
}

ChipToggle::ChipToggle (juce::String text) : juce::Button (std::move (text))
{
    setClickingTogglesState (true);
}

void ChipToggle::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto b = getLocalBounds().toFloat();
    const float h = b.getHeight();
    const bool on = getToggleState();
    g.setColour (theme::control.brighter (highlighted ? 0.15f : 0.0f));
    g.fillRoundedRectangle (b, h * 0.25f);
    const float d = h * 0.4f;
    const auto dot = juce::Rectangle<float> (d, d).withCentre ({b.getX() + h * 0.6f, b.getCentreY()});
    if (on)
    {
        g.setColour (theme::accent);
        g.fillEllipse (dot);
    }
    else
    {
        g.setColour (theme::dim);
        g.drawEllipse (dot, juce::jmax (1.0f, h * 0.05f));
    }
    g.setColour (on ? theme::ink : theme::dim);
    g.setFont (theme::font (h * 0.46f, 0.05f));
    g.drawText (getButtonText(), b.withTrimmedLeft (h * 1.1f), juce::Justification::centredLeft);
}

// ---- スペクトル ----

SpectrumView::SpectrumView (const SpectrumTap& t, SpectrumTap::Stream b, SpectrumTap::Stream a, float lo, float hi,
                            juce::String loLabel, juce::String hiLabel)
    : tap (t), beforeStream (b), afterStream (a), minHz (lo), maxHz (hi), minLabel (std::move (loLabel)),
      maxLabel (std::move (hiLabel))
{
    setInterceptsMouseClicks (false, false);
    std::vector<float> ones (static_cast<std::size_t> (fftSize), 1.0f);
    window.multiplyWithWindowingTable (ones.data(), ones.size());
    for (auto v : ones)
        windowSum += v;
}

void SpectrumView::update (double sampleRate)
{
    analyse (beforeStream, sampleRate, before);
    analyse (afterStream, sampleRate, after);
    repaint();
}

void SpectrumView::analyse (SpectrumTap::Stream s, double sampleRate, std::vector<float>& smoothed)
{
    std::fill (fftData.begin(), fftData.end(), 0.0f);
    tap.readLatest (s, fftData.data(), fftSize);
    window.multiplyWithWindowingTable (fftData.data(), static_cast<size_t> (fftSize));
    fft.performFrequencyOnlyForwardTransform (fftData.data(), true);

    // 正弦波のピークが 0 dB になるように揃える
    const float norm = 2.0f / windowSum;
    const double binHz = sampleRate / fftSize;
    // 上がるときはすぐに追い、下がるときは 0.2 秒の時定数で前の形を残す (30 Hz で呼ばれるとき)。
    // 上がるときもならすと、0.1 秒ほどのサ行が出きる前に消えて、De-esser の効きが見えない
    constexpr float keep = 0.846f;
    for (int i = 0; i < numPoints; ++i)
    {
        // 表示の 1 点が受け持つ周波数の幅のうち、いちばん大きいビンを使う
        const float f0 = minHz * std::pow (maxHz / minHz, (i - 0.5f) / (numPoints - 1));
        const float f1 = minHz * std::pow (maxHz / minHz, (i + 0.5f) / (numPoints - 1));
        int b0 = juce::jlimit (1, fftSize / 2 - 1, static_cast<int> (std::floor (f0 / binHz)));
        int b1 = juce::jlimit (b0, fftSize / 2 - 1, static_cast<int> (std::ceil (f1 / binHz)));
        float mag = 0.0f;
        for (int b = b0; b <= b1; ++b)
            mag = juce::jmax (mag, fftData[static_cast<std::size_t> (b)]);
        const float db = juce::jlimit (minDb - 10.0f, maxDb + 10.0f,
                                       20.0f * std::log10 (juce::jmax (1.0e-9f, mag * norm)));
        auto& v = smoothed[static_cast<std::size_t> (i)];
        v = db > v ? db : keep * v + (1.0f - keep) * db;
    }
}

float SpectrumView::xFor (float hz) const
{
    return getWidth() * std::log (hz / minHz) / std::log (maxHz / minHz);
}

float SpectrumView::yFor (float db) const
{
    return juce::jlimit (0.0f, static_cast<float> (getHeight()),
                         getHeight() * (maxDb - db) / (maxDb - minDb));
}

void SpectrumView::paint (juce::Graphics& g)
{
    const float s = scaleOf (*this);
    const auto b = getLocalBounds().toFloat();
    const float corner = 8.0f * s;
    g.setColour (theme::control);
    g.fillRoundedRectangle (b, corner);

    juce::Graphics::ScopedSaveState save (g);
    juce::Path clip;
    clip.addRoundedRectangle (b, corner);
    g.reduceClipRegion (clip);

    auto px = [this] (int i) { return getWidth() * static_cast<float> (i) / (numPoints - 1); };

    // 削った分: BEFORE の線から AFTER の線までを朱で塗る
    juce::Path removed;
    removed.startNewSubPath (px (0), yFor (before[0]));
    for (int i = 1; i < numPoints; ++i)
        removed.lineTo (px (i), yFor (before[static_cast<std::size_t> (i)]));
    for (int i = numPoints - 1; i >= 0; --i)
        removed.lineTo (px (i), yFor (juce::jmin (after[static_cast<std::size_t> (i)], before[static_cast<std::size_t> (i)])));
    removed.closeSubPath();
    g.setColour (theme::accent.withAlpha (0.85f));
    g.fillPath (removed);

    // AFTER: 下を薄く塗り、線を白で
    juce::Path line;
    line.startNewSubPath (px (0), yFor (after[0]));
    for (int i = 1; i < numPoints; ++i)
        line.lineTo (px (i), yFor (after[static_cast<std::size_t> (i)]));
    juce::Path fill (line);
    fill.lineTo (b.getRight(), b.getBottom());
    fill.lineTo (b.getX(), b.getBottom());
    fill.closeSubPath();
    g.setColour (theme::ink.withAlpha (0.16f));
    g.fillPath (fill);
    g.setColour (theme::ink);
    g.strokePath (line, juce::PathStrokeType (1.5f * s, juce::PathStrokeType::curved));

    if (markerHz)
        if (const float hz = markerHz(); hz > 0.0f)
        {
            const float x = xFor (hz);
            g.setColour (theme::accent.withAlpha (0.8f));
            const float dash[] = {3.0f * s, 4.0f * s};
            g.drawDashedLine ({x, 0.0f, x, b.getBottom()}, dash, 2, 1.0f * s);
        }

    if (! bandHz.isEmpty())
    {
        g.setColour (theme::accent.withAlpha (0.6f));
        const float x0 = xFor (bandHz.getStart()), x1 = xFor (bandHz.getEnd());
        g.fillRect (juce::Rectangle<float> (x0, 0.0f, x1 - x0, 3.0f * s));
    }

    g.setColour (theme::dim);
    g.setFont (theme::font (10.0f * s));
    const auto labels = b.reduced (6.0f * s, 4.0f * s);
    g.drawText (minLabel, labels, juce::Justification::bottomLeft);
    g.drawText (maxLabel, labels, juce::Justification::bottomRight);
}

// ---- 波形 ----

WaveView::WaveView (const WaveTap& t, Source src) : tap (t), source (src)
{
    setInterceptsMouseClicks (false, false);
}

void WaveView::update()
{
    tap.readLatest (columns);
    repaint();
}

void WaveView::paint (juce::Graphics& g)
{
    const float s = scaleOf (*this);
    const auto b = getLocalBounds().toFloat();
    g.setColour (theme::control);
    g.fillRoundedRectangle (b, 8.0f * s);

    const float mid = b.getCentreY();
    const float half = b.getHeight() * 0.46f;
    const float colW = b.getWidth() / WaveTap::columns;
    const float barW = juce::jmax (1.0f, colW * 0.66f);

    juce::RectangleList<float> afterBars, removedBars;
    for (int i = 0; i < WaveTap::columns; ++i)
    {
        const auto& c = columns[static_cast<std::size_t> (i)];
        const float before = source == Source::gate ? c.gateBefore : c.compBefore;
        const float after = source == Source::gate ? c.gateAfter : c.compAfter;
        const float hb = levelToFraction (before) * half;
        const float ha = juce::jmin (hb, levelToFraction (after) * half);
        const float x = b.getX() + colW * (i + 0.5f) - barW * 0.5f;
        if (ha > 0.0f)
            afterBars.add (x, mid - ha, barW, ha * 2.0f);
        if (hb - ha > 0.3f)
        {
            removedBars.add (x, mid - hb, barW, hb - ha);
            removedBars.add (x, mid + ha, barW, hb - ha);
        }
    }
    g.setColour (theme::ink);
    g.fillRectList (afterBars);
    g.setColour (theme::accent);
    g.fillRectList (removedBars);
}

// ---- メーター ----

LevelMeter::LevelMeter (PeakMeter& m, juce::String l) : meter (m), label (std::move (l))
{
    setInterceptsMouseClicks (false, false);
}

void LevelMeter::update()
{
    const float peak = meter.take();
    const float db = peak > 0.0f ? 20.0f * std::log10 (peak) : -100.0f;
    // 30 Hz で呼ばれるとき、1 秒で約 20 dB 落ちる
    levelDb = juce::jmax (db, levelDb - 0.7f);
    repaint();
}

void LevelMeter::paint (juce::Graphics& g)
{
    const float s = scaleOf (*this);
    const auto b = getLocalBounds().toFloat();
    const float labelH = 16.0f * s;
    const auto bar = b.withTrimmedBottom (labelH + 4.0f * s).withSizeKeepingCentre (8.0f * s, b.getHeight() - labelH - 4.0f * s);
    g.setColour (theme::control);
    g.fillRoundedRectangle (bar, bar.getWidth() * 0.5f);
    const float f = juce::jlimit (0.0f, 1.0f, (levelDb + 60.0f) / 60.0f);
    if (f > 0.0f)
    {
        g.setColour (theme::ink.withAlpha (0.75f));
        g.fillRoundedRectangle (bar.withTrimmedTop (bar.getHeight() * (1.0f - f)), bar.getWidth() * 0.5f);
    }
    g.setColour (theme::dim);
    g.setFont (theme::font (10.0f * s, 0.1f));
    g.drawText (label, b.withTop (b.getBottom() - labelH), juce::Justification::centred);
}

} // namespace kowane
