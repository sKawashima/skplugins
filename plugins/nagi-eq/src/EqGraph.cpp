#include "EqGraph.h"

#include "Theme.h"

namespace nagi
{

namespace
{
using skp::dsp::BandType;

constexpr float analyzerTopDb = 0.0f, analyzerBottomDb = -90.0f;
constexpr int refreshHz = 30;

bool isPass (BandType t) noexcept
{
    return t == BandType::highPass || t == BandType::lowPass;
}

juce::String formatFreq (double f)
{
    if (f >= 1000.0)
        return juce::String (f / 1000.0, f >= 10000.0 ? 1 : 2) + " kHz";
    return juce::String (f, f < 100.0 ? 1 : 0) + " Hz";
}

juce::Font font (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
}

/** 右クリックメニューの種類のアイコン (22 × 16)。形はモックと同じ */
juce::Path typeIcon (int type)
{
    juce::Path p;
    switch (type)
    {
    case 0:
        p.startNewSubPath (0, 15);
        p.quadraticTo (5, 15, 8, 5);
        p.lineTo (22, 5);
        break;
    case 1:
        p.startNewSubPath (0, 4);
        p.lineTo (6, 4);
        p.quadraticTo (9, 4, 11, 10);
        p.lineTo (22, 10);
        break;
    case 2:
        p.startNewSubPath (0, 12);
        p.cubicTo (7, 12, 8, 3, 11, 3);
        p.cubicTo (14, 3, 15, 12, 22, 12);
        break;
    case 3:
        p.startNewSubPath (0, 10);
        p.lineTo (11, 10);
        p.quadraticTo (13, 4, 16, 4);
        p.lineTo (22, 4);
        break;
    default:
        p.startNewSubPath (0, 5);
        p.lineTo (14, 5);
        p.quadraticTo (17, 5, 22, 15);
        break;
    }
    return p;
}
} // namespace

EqGraph::EqGraph (NagiEqProcessor& p) : processor (p)
{
    setWantsKeyboardFocus (false);
    startTimerHz (refreshHz);
}

EqGraph::~EqGraph()
{
    stopTimer();
    // 選択はエディターと一緒に消えるので、ソロも切る (見えないままソロが続かないように)
    processor.soloBand.store (-1);
}

// ---- 座標 ----

float EqGraph::scale() const
{
    // エディターと同じ拡大率にする (グラフの幅だけで決めると、横に広げたときに文字や点まで大きくなる)
    if (const auto* editor = getParentComponent())
        return theme::uiScale (editor->getWidth(), editor->getHeight());
    return theme::uiScale (getWidth(), getHeight());
}

juce::Rectangle<float> EqGraph::plotArea() const
{
    return getLocalBounds().toFloat().withTrimmedBottom (22.0f * scale());
}

float EqGraph::freqToX (double f) const
{
    const auto a = plotArea();
    return a.getX() + a.getWidth() * static_cast<float> (std::log (f / minFreq) / std::log (maxFreq / minFreq));
}

double EqGraph::xToFreq (float x) const
{
    const auto a = plotArea();
    const double t = juce::jlimit (0.0, 1.0, static_cast<double> ((x - a.getX()) / a.getWidth()));
    return minFreq * std::pow (static_cast<double> (maxFreq) / minFreq, t);
}

float EqGraph::range() const
{
    const int i = juce::jlimit (0, 2, processor.uiSettings.rangeIndex.load());
    return rangeChoices[i];
}

AnalyzerMode EqGraph::mode() const
{
    return static_cast<AnalyzerMode> (juce::jlimit (0, 2, processor.uiSettings.analyzerMode.load()));
}

bool EqGraph::peakHoldOn() const
{
    return processor.uiSettings.peakHold.load();
}

float EqGraph::gainToY (double db) const
{
    const auto a = plotArea();
    return a.getCentreY() - static_cast<float> (db / range()) * a.getHeight() * 0.5f;
}

double EqGraph::yToGain (float y) const
{
    const auto a = plotArea();
    return (a.getCentreY() - y) / (a.getHeight() * 0.5f) * range();
}

float EqGraph::levelToY (float dbfs) const
{
    const auto a = plotArea();
    const float t = (analyzerTopDb - dbfs) / (analyzerTopDb - analyzerBottomDb);
    return juce::jlimit (a.getY(), a.getBottom(), a.getY() + t * a.getHeight());
}

// ---- パラメータ ----

juce::RangedAudioParameter* EqGraph::param (int band, BandParam p) const
{
    return processor.parameters.getParameter (bandParamId (band, p));
}

float EqGraph::value (int band, BandParam p) const
{
    const auto* prm = param (band, p);
    return prm->convertFrom0to1 (prm->getValue());
}

void EqGraph::setValue (int band, BandParam p, float v)
{
    auto* prm = param (band, p);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

void EqGraph::beginGesture (int band, BandParam p)
{
    param (band, p)->beginChangeGesture();
}

void EqGraph::endGesture (int band, BandParam p)
{
    param (band, p)->endChangeGesture();
}

juce::Point<float> EqGraph::nodePosition (int band) const
{
    const auto& bp = processor.bandParams[static_cast<size_t> (band)];
    const auto s = bp.settings();
    const float y =
        isPass (s.type) ? gainToY (0.0) : gainToY (juce::jlimit (-range(), range(), static_cast<float> (s.gainDb)));
    return {freqToX (s.freq), y};
}

int EqGraph::hitNode (juce::Point<float> pos) const
{
    const float r = 14.0f * scale();
    int best = -1;
    float bestDist = r;
    // 番号の大きい方 (上に描く方) を優先する
    for (int b = maxBands - 1; b >= 0; --b)
    {
        if (!processor.bandParams[static_cast<size_t> (b)].isUsed())
            continue;
        const float d = nodePosition (b).getDistanceFrom (pos);
        if (d < bestDist)
        {
            best = b;
            bestDist = d;
        }
    }
    return best;
}

juce::Rectangle<float> EqGraph::qBarBounds() const
{
    const auto s = processor.bandParams[static_cast<size_t> (selected)].settings();
    const double half = std::pow (2.0, skp::dsp::qToOctaves (s.q) / 2.0);
    const float x1 = freqToX (s.freq / half), x2 = freqToX (s.freq * half);
    const float y = plotArea().getBottom() - 22.0f * scale();
    return {x1, y, x2 - x1, 0.0f};
}

EqGraph::Drag EqGraph::hitQHandle (juce::Point<float> pos) const
{
    if (selected < 0 || !processor.bandParams[static_cast<size_t> (selected)].isUsed())
        return Drag::none;
    const auto bar = qBarBounds();
    const float r = 10.0f * scale();
    if (pos.getDistanceFrom ({bar.getX(), bar.getY()}) < r)
        return Drag::qLow;
    if (pos.getDistanceFrom ({bar.getRight(), bar.getY()}) < r)
        return Drag::qHigh;
    return Drag::none;
}

// ---- 表示 ----

void EqGraph::updateDisplayFrequencies()
{
    displaySampleRate = processor.getDisplaySampleRate();
    const int n = juce::jmax (16, static_cast<int> (plotArea().getWidth() / 2.0f));
    displayFreqs.resize (static_cast<size_t> (n));
    for (int i = 0; i < n; ++i)
        displayFreqs[static_cast<size_t> (i)] =
            static_cast<float> (minFreq * std::pow (static_cast<double> (maxFreq) / minFreq, i / (n - 1.0)));
    preAnalyzer.setDisplayFrequencies (displayFreqs, displaySampleRate);
    postAnalyzer.setDisplayFrequencies (displayFreqs, displaySampleRate);
}

void EqGraph::resized()
{
    updateDisplayFrequencies();
}

void EqGraph::timerCallback()
{
    if (!juce::approximatelyEqual (displaySampleRate, processor.getDisplaySampleRate()))
        updateDisplayFrequencies();
    // オフのあいだは最大値を残さない (オフにした時点で消える。状態の読み込みでオフになったときも同じ)
    const bool hold = peakHoldOn();
    preAnalyzer.setPeakHold (hold);
    postAnalyzer.setPeakHold (hold);
    preAnalyzer.update (processor.preTap);
    postAnalyzer.update (processor.postTap);
    // 取り消しや状態の読み込みで、選んでいるバンドが消えたときにもソロを切る
    syncSolo();
    repaint();
}

void EqGraph::paint (juce::Graphics& g)
{
    using namespace theme;
    const float s = scale();
    const auto area = plotArea();
    const float r = range();
    const double sr = processor.getDisplaySampleRate();

    g.setColour (panel);
    g.fillRoundedRectangle (area, 4.0f * s);

    {
        juce::Graphics::ScopedSaveState save (g);
        juce::Path clip;
        clip.addRoundedRectangle (area, 4.0f * s);
        g.reduceClipRegion (clip);

        // 目盛り
        g.setColour (grid);
        for (double f : {20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0})
            g.drawVerticalLine (juce::roundToInt (freqToX (f)), area.getY(), area.getBottom());
        for (int i = -3; i <= 3; ++i)
        {
            const float y = gainToY (r * i / 4.0f);
            g.setColour (grid);
            g.drawHorizontalLine (juce::roundToInt (y), area.getX(), area.getRight());
        }

        // アナライザー
        const auto m = mode();
        const auto& filled = m == AnalyzerMode::pre ? preAnalyzer : postAnalyzer;
        // ソロのあいだは、塗ったスペクトル (EQ の後の音 = ソロの音) を紫にする
        const bool solo = soloActive();
        const auto fillColour = solo && m != AnalyzerMode::pre ? accent : spectrum;
        const auto spectrumPath = [&] (const std::vector<float>& levels)
        {
            juce::Path p;
            for (size_t i = 0; i < displayFreqs.size(); ++i)
            {
                const juce::Point<float> pt{freqToX (displayFreqs[i]), levelToY (levels[i])};
                if (i == 0)
                    p.startNewSubPath (pt);
                else
                    p.lineTo (pt);
            }
            return p;
        };
        if (!displayFreqs.empty())
        {
            auto fill = spectrumPath (filled.levels());
            fill.lineTo (area.getRight(), area.getBottom());
            fill.lineTo (area.getX(), area.getBottom());
            fill.closeSubPath();
            g.setGradientFill (juce::ColourGradient (fillColour.withAlpha (solo ? 0.45f : 0.35f), 0, area.getY(),
                                                     fillColour.withAlpha (0.02f), 0, area.getBottom(), false));
            g.fillPath (fill);

            if (m == AnalyzerMode::both)
            {
                g.setColour (preLine.withAlpha (0.8f));
                g.strokePath (spectrumPath (preAnalyzer.levels()), juce::PathStrokeType (1.2f * s));
            }
            if (peakHoldOn())
            {
                g.setColour (accent.withAlpha (0.55f));
                g.strokePath (spectrumPath (filled.peaks()), juce::PathStrokeType (1.0f * s));
            }
        }

        // ソロで聞いている帯域の外を暗くする
        if (solo)
        {
            const auto range = core::soloRange (processor.bandParams[static_cast<size_t> (selected)].settings(),
                                                xToFreq (area.getX()), xToFreq (area.getRight()), sr);
            const float x0 = juce::jlimit (area.getX(), area.getRight(), freqToX (range.low));
            const float x1 = juce::jlimit (area.getX(), area.getRight(), freqToX (range.high));
            g.setColour (background.withAlpha (0.55f));
            g.fillRect (area.withRight (x0));
            g.fillRect (area.withLeft (x1));
        }

        // バンドの特性
        std::vector<skp::dsp::BandDesign> designs;
        std::vector<int> active;
        for (int b = 0; b < maxBands; ++b)
        {
            const auto& bp = processor.bandParams[static_cast<size_t> (b)];
            if (bp.isUsed() && bp.isOn())
            {
                designs.push_back (skp::dsp::designBand (bp.settings(), sr));
                active.push_back (b);
            }
        }
        const int steps = juce::jmax (32, static_cast<int> (area.getWidth() / 2.0f));
        const auto curveAt = [&] (int i)
        { return xToFreq (area.getX() + area.getWidth() * i / static_cast<float> (steps)); };

        if (selected >= 0 && processor.bandParams[static_cast<size_t> (selected)].isUsed())
        {
            const auto d = skp::dsp::designBand (processor.bandParams[static_cast<size_t> (selected)].settings(), sr);
            juce::Path p;
            p.startNewSubPath (area.getX(), gainToY (0.0));
            for (int i = 0; i <= steps; ++i)
            {
                const double f = curveAt (i);
                p.lineTo (freqToX (f),
                          juce::jlimit (area.getY(), area.getBottom(), gainToY (skp::dsp::magnitudeDb (d, f, sr))));
            }
            p.lineTo (area.getRight(), gainToY (0.0));
            p.closeSubPath();
            const float y0 = gainToY (0.0);
            g.setGradientFill (juce::ColourGradient (accent.withAlpha (0.35f), 0, y0 - area.getHeight() * 0.25f,
                                                     accent.withAlpha (0.05f), 0, y0, false));
            g.fillPath (p);
        }

        juce::Path curve;
        for (int i = 0; i <= steps; ++i)
        {
            const double f = curveAt (i);
            double db = 0.0;
            for (const auto& d : designs)
                db += skp::dsp::magnitudeDb (d, f, sr);
            const juce::Point<float> pt{freqToX (f),
                                        juce::jlimit (area.getY() - 4.0f, area.getBottom() + 4.0f, gainToY (db))};
            if (i == 0)
                curve.startNewSubPath (pt);
            else
                curve.lineTo (pt);
        }
        // ソロのあいだは、EQ 全体のカーブを薄くし、聞いている形 (バンドパスなど) を白の点線で描く
        g.setColour (solo ? accent.withAlpha (0.35f) : accent);
        g.strokePath (curve,
                      juce::PathStrokeType (2.5f * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        if (solo)
        {
            const auto d = core::designSolo (processor.bandParams[static_cast<size_t> (selected)].settings(), sr);
            juce::Path line;
            for (int i = 0; i <= steps; ++i)
            {
                const double f = curveAt (i);
                const juce::Point<float> pt{freqToX (f), juce::jlimit (area.getY() - 4.0f, area.getBottom() + 4.0f,
                                                                       gainToY (core::soloMagnitudeDb (d, f, sr)))};
                if (i == 0)
                    line.startNewSubPath (pt);
                else
                    line.lineTo (pt);
            }
            const float dash[] = {5.0f * s, 4.0f * s};
            juce::Path dashed;
            juce::PathStrokeType (1.5f * s).createDashedStroke (dashed, line, dash, 2);
            g.setColour (ink);
            g.fillPath (dashed);
        }

        // Q の棒
        if (selected >= 0 && processor.bandParams[static_cast<size_t> (selected)].isUsed())
        {
            const auto bar = qBarBounds();
            const auto node = nodePosition (selected);
            const float dash[] = {3.0f * s, 4.0f * s};
            g.setColour (accent.withAlpha (0.6f));
            g.drawDashedLine ({bar.getX(), node.y, bar.getX(), bar.getY()}, dash, 2, 1.0f);
            g.drawDashedLine ({bar.getRight(), node.y, bar.getRight(), bar.getY()}, dash, 2, 1.0f);
            g.setColour (accent);
            g.drawLine (bar.getX(), bar.getY(), bar.getRight(), bar.getY(), 3.0f * s);
            for (float x : {bar.getX(), bar.getRight()})
            {
                const juce::Rectangle<float> h (x - 3.5f * s, bar.getY() - 8.0f * s, 7.0f * s, 16.0f * s);
                g.setColour (panel);
                g.fillRoundedRectangle (h, 2.0f * s);
                g.setColour (accent);
                g.drawRoundedRectangle (h, 2.0f * s, 2.0f * s);
            }
            const double q = processor.bandParams[static_cast<size_t> (selected)].q->load();
            g.setFont (font (11.0f * s));
            g.drawText (
                "Q " + juce::String (q, 2) + juce::String::fromUTF8 (" · ") +
                    juce::String (skp::dsp::qToOctaves (q), 1) + " oct",
                juce::Rectangle<float> (bar.getCentreX() - 80.0f * s, bar.getY() - 26.0f * s, 160.0f * s, 14.0f * s),
                juce::Justification::centred);
        }
    }

    // ソロの札。点とボタンより先に描き、左上の近くの点やソロを切るボタンを隠さない
    if (soloActive())
        paintSoloBadge (g);

    // バンドの点
    for (int b = 0; b < maxBands; ++b)
    {
        const auto& bp = processor.bandParams[static_cast<size_t> (b)];
        if (!bp.isUsed())
            continue;
        const auto pos = nodePosition (b);
        const bool sel = b == selected;
        const float rad = (sel ? 9.5f : 7.5f) * s + (b == hovered && !sel ? 1.0f * s : 0.0f);
        const auto c = typeColour (static_cast<int> (bp.settings().type));
        const juce::Rectangle<float> dot (pos.x - rad, pos.y - rad, rad * 2, rad * 2);
        if (bp.isOn())
        {
            g.setColour (c);
            g.fillEllipse (dot);
        }
        else
        {
            // オフ: 中を抜いた暗い輪
            g.setColour (panel);
            g.fillEllipse (dot);
            g.setColour (c.withMultipliedAlpha (0.5f));
            g.drawEllipse (dot.reduced (0.75f * s), 1.5f * s);
        }
        if (sel)
        {
            g.setColour (ink);
            g.drawEllipse (dot, 2.0f * s);
        }
        g.setColour (bp.isOn() ? accentInk : c.withMultipliedAlpha (0.6f));
        g.setFont (font (9.5f * s, true));
        g.drawText (juce::String (b + 1), juce::Rectangle<float> (pos.x - rad, pos.y - rad, rad * 2, rad * 2),
                    juce::Justification::centred);
    }

    // 選んでいる点の上の、オン/オフと削除のボタン
    if (nodeButtonsVisible())
    {
        const bool on = processor.bandParams[static_cast<size_t> (selected)].isOn();
        for (const auto which : {NodeButton::power, NodeButton::solo, NodeButton::remove})
        {
            const auto b = nodeButtonBounds (which);
            const bool hot = which == hoveredButton;
            // ソロが入っているあいだは、ソロのボタンを紫で塗る
            const bool lit = which == NodeButton::solo && soloing;
            g.setColour (lit ? accent : popup);
            g.fillEllipse (b);
            g.setColour (lit ? accent : (hot ? dim : grid));
            g.drawEllipse (b, 1.0f * s);
            const auto ic = b.reduced (b.getWidth() * 0.3f);
            juce::Path path;
            if (which == NodeButton::power)
            {
                // 電源の印: 上の開いた円弧と縦線
                path.addCentredArc (ic.getCentreX(), ic.getCentreY(), ic.getWidth() * 0.5f, ic.getHeight() * 0.5f, 0.0f,
                                    juce::MathConstants<float>::pi * 0.2f, juce::MathConstants<float>::pi * 1.8f, true);
                path.startNewSubPath (ic.getCentreX(), ic.getY() - 0.5f * s);
                path.lineTo (ic.getCentreX(), ic.getCentreY());
                g.setColour (on ? accent : (hot ? ink : dim));
            }
            else if (which == NodeButton::solo)
            {
                // ヘッドホンの印: 上の半円のバンドと、左右の耳当て
                const float cx = ic.getCentreX(), w = ic.getWidth(), top = ic.getY() + 0.5f * s;
                const float earTop = ic.getCentreY() + 0.5f * s, bottom = ic.getBottom() + 1.0f * s;
                path.startNewSubPath (cx - w * 0.5f, earTop);
                path.cubicTo (cx - w * 0.5f, top - w * 0.15f, cx + w * 0.5f, top - w * 0.15f, cx + w * 0.5f, earTop);
                const float earW = w * 0.28f;
                path.addRoundedRectangle (cx - w * 0.5f - earW * 0.3f, earTop, earW, bottom - earTop, 1.0f * s);
                path.addRoundedRectangle (cx + w * 0.5f - earW * 0.7f, earTop, earW, bottom - earTop, 1.0f * s);
                g.setColour (lit ? accentInk : (hot ? ink : dim));
            }
            else
            {
                path.startNewSubPath (ic.getTopLeft());
                path.lineTo (ic.getBottomRight());
                path.startNewSubPath (ic.getTopRight());
                path.lineTo (ic.getBottomLeft());
                g.setColour (hot ? ink : dim);
            }
            g.strokePath (path,
                          juce::PathStrokeType (1.4f * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }

    // 選んでいるバンドの数値。普段は右上に小さく出し、ドラッグしているあいだは操作している点 (または Q の棒)
    // の近くに出す
    if (selected >= 0 && processor.bandParams[static_cast<size_t> (selected)].isUsed())
    {
        const auto st = processor.bandParams[static_cast<size_t> (selected)].settings();
        const float w = 136.0f * s, h = 42.0f * s, gap = 14.0f * s;
        juce::Rectangle<float> box;
        if (drag == Drag::node)
        {
            // 点の右上。はみ出すなら左や下に回す
            const auto p = nodePosition (selected);
            box = {p.x + gap, p.y - gap - h, w, h};
            if (box.getRight() > area.getRight() - 4.0f * s)
                box.setX (p.x - gap - w);
            if (box.getY() < area.getY() + 4.0f * s)
                box.setY (p.y + gap);
        }
        else if (drag == Drag::qLow || drag == Drag::qHigh)
        {
            // Q の棒の上の文字のさらに上
            const auto bar = qBarBounds();
            box = {bar.getCentreX() - w * 0.5f, bar.getY() - 26.0f * s - h, w, h};
        }
        else
        {
            // 右上の「?」の左隣
            box = {helpIconBounds().getX() - 8.0f * s - w, area.getY() + 10.0f * s, w, h};
        }
        box = box.constrainedWithin (area.reduced (4.0f * s));

        g.setColour (popup);
        g.fillRoundedRectangle (box, 6.0f * s);
        g.setColour (grid);
        g.drawRoundedRectangle (box, 6.0f * s, 1.0f);
        const auto inner = box.reduced (10.0f * s, 6.0f * s);
        const auto row = inner.withHeight (17.0f * s);
        const auto row2 = inner.withTrimmedTop (17.0f * s);
        g.setColour (ink);
        g.setFont (font (13.0f * s));
        g.drawText (formatFreq (st.freq), row.withWidth (row.getWidth() * 0.52f), juce::Justification::centredLeft);
        g.drawText (isPass (st.type) ? slopeNames[st.sections - 1] : juce::String (st.gainDb, 1) + " dB",
                    row.withTrimmedLeft (row.getWidth() * 0.52f), juce::Justification::centredLeft);
        g.setColour (dim);
        g.setFont (font (10.0f * s));
        g.drawText ("Q " + juce::String (st.q, 2), row2.withWidth (row2.getWidth() * 0.52f),
                    juce::Justification::centredLeft);
        g.drawText (juce::String (skp::dsp::qToOctaves (st.q), 1) + " oct",
                    row2.withTrimmedLeft (row2.getWidth() * 0.52f), juce::Justification::centredLeft);
    }

    // 目盛りの数字
    g.setColour (dim);
    g.setFont (font (11.0f * s));
    for (int i = -1; i <= 1; i += 2)
    {
        const float db = r * i / 2.0f;
        g.drawText ((db > 0 ? "+" : "") + juce::String (static_cast<int> (db)),
                    juce::Rectangle<float> (area.getX() + 6.0f * s, gainToY (db) - 16.0f * s, 40.0f * s, 14.0f * s),
                    juce::Justification::centredLeft);
    }
    g.drawText ("0", juce::Rectangle<float> (area.getX() + 6.0f * s, gainToY (0.0) - 16.0f * s, 40.0f * s, 14.0f * s),
                juce::Justification::centredLeft);

    g.setFont (font (11.0f * s));
    const std::pair<double, const char*> labels[] = {{20, "20"},   {50, "50"},   {100, "100"},
                                                     {200, "200"}, {500, "500"}, {1000, "1k"},
                                                     {2000, "2k"}, {5000, "5k"}, {10000, "10k"}};
    for (const auto& [f, l] : labels)
        g.drawText (l,
                    juce::Rectangle<float> (freqToX (f) - 20.0f * s, area.getBottom() + 4.0f * s, 40.0f * s, 16.0f * s),
                    juce::Justification::centred);

    paintHelp (g);
}

void EqGraph::paintHelp (juce::Graphics& g) const
{
    using namespace theme;
    const float s = scale();
    const auto icon = helpIconBounds();

    g.setColour (helpHovered ? ink : dim);
    g.drawEllipse (icon.reduced (0.5f * s), 1.2f * s);
    g.setFont (font (11.0f * s, true));
    g.drawText ("?", icon, juce::Justification::centred);

    if (!helpHovered)
        return;

    // 操作の一覧。左に操作、右にできること
    static const std::pair<const char*, const char*> rows[] = {
        {"Double-click empty space", "Add a bell"},
        {"Drag a point", "Frequency & gain"},
        {"Shift + drag", "Gain only"},
        {"Mouse wheel / Q bar ends", "Q (width)"},
        {"Right-click a point", "Type, slope, on/off"},
        {"Double-click a point", "On / off"},
        {"Buttons above a point", "On / off, solo, delete"},
    };
    const float rowH = 18.0f * s, pad = 12.0f * s, colW = 168.0f * s, valueW = 128.0f * s;
    // 「?」の下に、右端をそろえて出す
    const float panelW = pad * 2.0f + colW + valueW;
    const juce::Rectangle<float> panelBox (icon.getRight() - panelW, icon.getBottom() + 6.0f * s, panelW,
                                           pad * 2.0f + rowH * static_cast<float> (std::size (rows)));
    g.setColour (popup);
    g.fillRoundedRectangle (panelBox, 8.0f * s);
    g.setColour (grid);
    g.drawRoundedRectangle (panelBox, 8.0f * s, 1.0f * s);

    g.setFont (font (11.0f * s));
    float y = panelBox.getY() + pad;
    for (const auto& [action, result] : rows)
    {
        g.setColour (ink);
        g.drawText (action, juce::Rectangle<float> (panelBox.getX() + pad, y, colW, rowH),
                    juce::Justification::centredLeft);
        g.setColour (dim);
        g.drawText (result, juce::Rectangle<float> (panelBox.getX() + pad + colW, y, valueW, rowH),
                    juce::Justification::centredLeft);
        y += rowH;
    }
}

juce::Rectangle<float> EqGraph::helpIconBounds() const
{
    const float s = scale();
    const auto a = plotArea();
    return {a.getRight() - 10.0f * s - 18.0f * s, a.getY() + 10.0f * s, 18.0f * s, 18.0f * s};
}

bool EqGraph::nodeButtonsVisible() const
{
    return selected >= 0 && drag == Drag::none && processor.bandParams[static_cast<size_t> (selected)].isUsed();
}

juce::Rectangle<float> EqGraph::nodeButtonBounds (NodeButton which) const
{
    const float s = scale();
    const float d = 18.0f * s, gap = 4.0f * s, offset = 9.5f * s + 6.0f * s;
    const auto p = nodePosition (selected);
    const auto a = plotArea();
    // 点のすぐ上。上端に近いときは下に出す
    float y = p.y - offset - d;
    if (y < a.getY() + 4.0f * s)
        y = p.y + offset;
    // 電源・ソロ・削除の順に、点の真上を中心に並べる
    const int index = which == NodeButton::power ? 0 : (which == NodeButton::solo ? 1 : 2);
    const float left = p.x - d * 1.5f - gap;
    return {left + static_cast<float> (index) * (d + gap), y, d, d};
}

EqGraph::NodeButton EqGraph::hitNodeButton (juce::Point<float> pos) const
{
    if (!nodeButtonsVisible())
        return NodeButton::none;
    for (const auto which : {NodeButton::power, NodeButton::solo, NodeButton::remove})
        if (nodeButtonBounds (which).expanded (2.0f).contains (pos))
            return which;
    return NodeButton::none;
}

bool EqGraph::soloActive() const
{
    return soloing && selected >= 0 && processor.bandParams[static_cast<size_t> (selected)].isUsed();
}

void EqGraph::syncSolo()
{
    if (!soloActive())
        soloing = false;
    processor.soloBand.store (soloing ? selected : -1);
}

void EqGraph::paintSoloBadge (juce::Graphics& g) const
{
    using namespace theme;
    const float s = scale();
    const auto area = plotArea();
    const auto st = processor.bandParams[static_cast<size_t> (selected)].settings();

    const auto labelFont = font (10.0f * s, true).withExtraKerningFactor (0.15f);
    const auto textFont = font (11.0f * s);
    const juce::String label ("SOLO");
    const auto text = "Band " + juce::String (selected + 1) + juce::String::fromUTF8 (" · ") +
                      typeNames[static_cast<int> (st.type)] + juce::String::fromUTF8 (" · ") + formatFreq (st.freq);
    const float padX = 10.0f * s, gap = 8.0f * s, h = 22.0f * s;
    const float labelW = juce::GlyphArrangement::getStringWidth (labelFont, label);
    const float textW = juce::GlyphArrangement::getStringWidth (textFont, text);
    const juce::Rectangle<float> box (area.getX() + 12.0f * s, area.getY() + 10.0f * s,
                                      padX * 2.0f + labelW + gap + textW + 2.0f * s, h);

    g.setColour (popup);
    g.fillRoundedRectangle (box, 5.0f * s);
    g.setColour (accent);
    g.drawRoundedRectangle (box, 5.0f * s, 1.0f * s);
    auto inner = box.reduced (padX, 0.0f);
    g.setFont (labelFont);
    g.drawText (label, inner.removeFromLeft (labelW + 1.0f * s), juce::Justification::centredLeft);
    inner.removeFromLeft (gap);
    g.setColour (ink);
    g.setFont (textFont);
    g.drawText (text, inner, juce::Justification::centredLeft);
}

void EqGraph::toggleBand (int band)
{
    const bool on = processor.bandParams[static_cast<size_t> (band)].isOn();
    beginGesture (band, BandParam::on);
    setValue (band, BandParam::on, on ? 0.0f : 1.0f);
    endGesture (band, BandParam::on);
    repaint();
}

// ---- 操作 ----

void EqGraph::mouseMove (const juce::MouseEvent& e)
{
    const auto button = hitNodeButton (e.position);
    const int h = button == NodeButton::none ? hitNode (e.position) : -1;
    const bool help = h < 0 && helpIconBounds().expanded (2.0f).contains (e.position);
    if (h != hovered || help != helpHovered || button != hoveredButton)
    {
        hovered = h;
        helpHovered = help;
        hoveredButton = button;
        repaint();
    }
    setMouseCursor (h >= 0 || button != NodeButton::none || hitQHandle (e.position) != Drag::none
                        ? juce::MouseCursor::PointingHandCursor
                        : juce::MouseCursor::NormalCursor);
}

void EqGraph::mouseExit (const juce::MouseEvent&)
{
    hovered = -1;
    helpHovered = false;
    hoveredButton = NodeButton::none;
    repaint();
}

void EqGraph::mouseDown (const juce::MouseEvent& e)
{
    drag = Drag::none;

    if (e.mods.isPopupMenu())
    {
        const int n = hitNode (e.position);
        if (n >= 0)
        {
            selected = n;
            syncSolo();
            showBandMenu (n);
        }
        repaint();
        return;
    }

    if (const auto button = hitNodeButton (e.position); button != NodeButton::none)
    {
        if (button == NodeButton::power)
            toggleBand (selected);
        else if (button == NodeButton::solo)
        {
            soloing = !soloing;
            syncSolo();
            repaint();
        }
        else
            removeBand (selected);
        hoveredButton = NodeButton::none;
        return;
    }

    if (const auto q = hitQHandle (e.position); q != Drag::none)
    {
        drag = q;
        beginGesture (selected, BandParam::q);
        return;
    }

    const int n = hitNode (e.position);
    selected = n;
    // 別の点を選ぶとソロはその点に移り、空いている所を押して選択を外すとソロは切れる
    syncSolo();
    if (n >= 0)
    {
        drag = Drag::node;
        dragOffset = nodePosition (n) - e.position;
        dragStartPosition = e.position;
        dragStartGain = processor.bandParams[static_cast<size_t> (n)].gain->load();
        dragGainEdited = false;
        beginGesture (n, BandParam::freq);
        beginGesture (n, BandParam::gain);
    }
    repaint();
}

void EqGraph::mouseDrag (const juce::MouseEvent& e)
{
    if (selected < 0)
        return;

    if (drag == Drag::node)
    {
        const auto p = e.position + dragOffset;
        const auto type = processor.bandParams[static_cast<size_t> (selected)].settings().type;
        if (!e.mods.isShiftDown())
            setValue (selected, BandParam::freq, static_cast<float> (xToFreq (p.x)));
        // ゲインは、つかんだときの値に縦に動かした分を足す。一度も縦に動かしていなければ書き換えない
        const float dy = e.position.y - dragStartPosition.y;
        dragGainEdited = dragGainEdited || !juce::exactlyEqual (dy, 0.0f);
        if (!isPass (type) && dragGainEdited)
        {
            const auto delta = static_cast<float> (yToGain (dragStartPosition.y + dy) - yToGain (dragStartPosition.y));
            setValue (selected, BandParam::gain, juce::jlimit (minGain, maxGain, dragStartGain + delta));
        }
    }
    else if (drag == Drag::qLow || drag == Drag::qHigh)
    {
        const double fc = processor.bandParams[static_cast<size_t> (selected)].freq->load();
        const double half = std::abs (std::log2 (xToFreq (e.position.x) / fc));
        const double q = skp::dsp::octavesToQ (juce::jmax (0.01, 2.0 * half));
        setValue (selected, BandParam::q, juce::jlimit (minQ, maxQ, static_cast<float> (q)));
    }
    repaint();
}

void EqGraph::mouseUp (const juce::MouseEvent&)
{
    if (selected >= 0)
    {
        if (drag == Drag::node)
        {
            endGesture (selected, BandParam::freq);
            endGesture (selected, BandParam::gain);
        }
        else if (drag == Drag::qLow || drag == Drag::qHigh)
        {
            endGesture (selected, BandParam::q);
        }
    }
    drag = Drag::none;
}

void EqGraph::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        return;
    // ボタンを続けて押したときのダブルクリックは、ボタンの 2 回目の押下として mouseDown で処理済み
    if (hitNodeButton (e.position) != NodeButton::none)
        return;
    if (const int n = hitNode (e.position); n >= 0)
        toggleBand (n);
    else if (plotArea().contains (e.position) && hitQHandle (e.position) == Drag::none &&
             !helpIconBounds().expanded (2.0f).contains (e.position))
        addBand (e.position);
}

void EqGraph::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    const int target = hovered >= 0 ? hovered : selected;
    if (target < 0 || !processor.bandParams[static_cast<size_t> (target)].isUsed())
        return;
    const float q = processor.bandParams[static_cast<size_t> (target)].q->load();
    const float delta = (wheel.isReversed ? -wheel.deltaY : wheel.deltaY);
    beginGesture (target, BandParam::q);
    setValue (target, BandParam::q, juce::jlimit (minQ, maxQ, q * std::pow (2.0f, delta * 2.0f)));
    endGesture (target, BandParam::q);
    repaint();
}

void EqGraph::addBand (juce::Point<float> pos)
{
    int slot = -1;
    for (int b = 0; b < maxBands && slot < 0; ++b)
        if (!processor.bandParams[static_cast<size_t> (b)].isUsed())
            slot = b;
    if (slot < 0)
        return;

    const auto set = [this, slot] (BandParam p, float v)
    {
        beginGesture (slot, p);
        setValue (slot, p, v);
        endGesture (slot, p);
    };
    set (BandParam::type, static_cast<float> (BandType::bell));
    set (BandParam::freq, static_cast<float> (xToFreq (pos.x)));
    set (BandParam::gain, juce::jlimit (-range(), range(), static_cast<float> (yToGain (pos.y))));
    set (BandParam::q, defaultBellQ);
    set (BandParam::slope, static_cast<float> (defaultSlopeIndex));
    set (BandParam::on, 1.0f);
    set (BandParam::used, 1.0f);
    selected = slot;
    syncSolo();
    repaint();
}

void EqGraph::removeBand (int band)
{
    beginGesture (band, BandParam::used);
    setValue (band, BandParam::used, 0.0f);
    endGesture (band, BandParam::used);
    if (selected == band)
        selected = -1;
    hovered = -1;
    syncSolo();
    repaint();
}

void EqGraph::showBandMenu (int band)
{
    const auto st = processor.bandParams[static_cast<size_t> (band)].settings();
    const int currentType = static_cast<int> (st.type);

    juce::PopupMenu menu;
    menu.setLookAndFeel (&getLookAndFeel());
    for (int t = 0; t < 5; ++t)
    {
        auto icon = std::make_unique<juce::DrawablePath>();
        icon->setPath (typeIcon (t));
        icon->setFill (juce::FillType (juce::Colours::transparentBlack));
        icon->setStrokeFill (juce::FillType (t == currentType ? theme::accent : theme::ink));
        icon->setStrokeType (juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        juce::PopupMenu::Item item (typeNames[t]);
        item.itemID = 1 + t;
        item.isTicked = t == currentType;
        item.shortcutKeyDescription = typeShortNames[t];
        item.image = std::move (icon);
        menu.addItem (std::move (item));
    }
    menu.addSeparator();
    const bool pass = isPass (st.type);
    for (int k = 0; k < slopeNames.size(); ++k)
        menu.addItem (10 + k, "Slope " + slopeNames[k], pass, pass && st.sections == k + 1);
    menu.addSeparator();
    menu.addItem (20, "On", true, processor.bandParams[static_cast<size_t> (band)].isOn());
    menu.addSeparator();
    // 押せない説明の項目。JUCE は ID 0 を「何も選ばなかった」に使い、0 の項目には jassert
    // を出すので、使わない番号にする
    menu.addItem (30, "Delete");

    juce::Component::SafePointer<EqGraph> safe (this);
    menu.showMenuAsync (
        juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (
            juce::Rectangle<int> (juce::Desktop::getMousePosition(), juce::Desktop::getMousePosition()).expanded (1)),
        [safe, band] (int id)
        {
            if (safe == nullptr || id == 0)
                return;
            auto& self = *safe;
            const auto set = [&self, band] (BandParam p, float v)
            {
                self.beginGesture (band, p);
                self.setValue (band, p, v);
                self.endGesture (band, p);
            };
            if (id >= 1 && id <= 5)
                set (BandParam::type, static_cast<float> (id - 1));
            else if (id >= 10 && id < 10 + slopeNames.size())
                set (BandParam::slope, static_cast<float> (id - 10));
            else if (id == 20)
                set (BandParam::on, self.processor.bandParams[static_cast<size_t> (band)].isOn() ? 0.0f : 1.0f);
            else if (id == 30)
            {
                self.removeBand (band);
                return;
            }
            self.repaint();
        });
}

} // namespace nagi
