#include "RainbowBackground.h"

namespace rainbow
{
namespace
{
// 虹の色 (Issue #7 のビジュアル案と同じ)。最後に最初の色へ戻して、1 周をつなげる
const juce::Colour stops[] = {juce::Colour (0xffff3b5c), juce::Colour (0xffffb02e), juce::Colour (0xfff7f73a),
                              juce::Colour (0xff3ddc6a), juce::Colour (0xff2ec5ff), juce::Colour (0xff6a5cff),
                              juce::Colour (0xffff3bd4), juce::Colour (0xffff3b5c)};
constexpr int numStops = static_cast<int> (std::size (stops));

// t (0〜1) の位置の虹の色
juce::Colour colourAt (double t)
{
    t -= std::floor (t);
    const auto scaled = t * (numStops - 1);
    const auto index = juce::jlimit (0, numStops - 2, static_cast<int> (scaled));
    return stops[index].interpolatedWith (stops[index + 1], static_cast<float> (scaled - index));
}

void addStops (juce::ColourGradient& gradient)
{
    for (int i = 1; i < numStops - 1; ++i)
        gradient.addColour (static_cast<double> (i) / (numStops - 1), stops[i]);
}

void paintHue (juce::Graphics& g, juce::Rectangle<float> area, double phase)
{
    // 先頭の色 (#ff3b5c) から色相を 1 周させる
    const auto base = stops[0];
    g.setColour (juce::Colour::fromHSV (std::fmod (base.getHue() + static_cast<float> (phase), 1.0f),
                                        base.getSaturation(), base.getBrightness(), 1.0f));
    g.fillRect (area);
}

void paintFlow (juce::Graphics& g, juce::Rectangle<float> area, double phase)
{
    // 虹の 1 周をウィンドウ幅の 2 倍にする (案 R2 の色の幅の 2 倍)。右へ流れる
    const auto period = area.getWidth() * 2.0f;
    const auto offset = static_cast<float> (phase) * period;
    for (auto x = area.getX() + offset - period; x < area.getRight(); x += period)
    {
        juce::ColourGradient gradient (stops[0], x, 0.0f, stops[numStops - 1], x + period, 0.0f, false);
        addStops (gradient);
        g.setGradientFill (gradient);
        g.fillRect (juce::Rectangle<float> (x, area.getY(), period, area.getHeight()).getIntersection (area));
    }
}

void paintSpin (juce::Graphics& g, juce::Rectangle<float> area, double phase)
{
    // JUCE には円錐のグラデーションが無いので、中心からの細い扇形を並べて描く。
    // 扇形どうしの継ぎ目が見えないよう、少し重ねる
    constexpr int segments = 120;
    const auto centre = area.getCentre();
    const auto radius = std::hypot (area.getWidth(), area.getHeight()) * 0.5f + 2.0f;
    const auto step = juce::MathConstants<float>::twoPi / segments;
    const auto rotation = static_cast<float> (phase) * juce::MathConstants<float>::twoPi;

    juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (area.toNearestInt());
    for (int i = 0; i < segments; ++i)
    {
        const auto start = rotation + step * static_cast<float> (i);
        juce::Path wedge;
        wedge.startNewSubPath (centre);
        wedge.lineTo (centre.getPointOnCircumference (radius, start - step * 0.25f));
        wedge.lineTo (centre.getPointOnCircumference (radius, start + step * 1.25f));
        wedge.closeSubPath();
        g.setColour (colourAt ((static_cast<double> (i) + 0.5) / segments));
        g.fillPath (wedge);
    }
}
} // namespace

Mode next (Mode mode)
{
    switch (mode)
    {
    case Mode::hue:
        return Mode::flow;
    case Mode::flow:
        return Mode::spin;
    case Mode::spin:
        return Mode::off;
    case Mode::off:
        return Mode::hue;
    }
    return defaultMode;
}

Mode fromInt (int value)
{
    switch (value)
    {
    case static_cast<int> (Mode::off):
    case static_cast<int> (Mode::hue):
    case static_cast<int> (Mode::flow):
    case static_cast<int> (Mode::spin):
        return static_cast<Mode> (value);
    default:
        return defaultMode;
    }
}

void paint (juce::Graphics& g, juce::Rectangle<float> area, Mode mode, double phase)
{
    switch (mode)
    {
    case Mode::off:
        return;
    case Mode::hue:
        paintHue (g, area, phase);
        return;
    case Mode::flow:
        paintFlow (g, area, phase);
        return;
    case Mode::spin:
        paintSpin (g, area, phase);
        return;
    }
}

} // namespace rainbow
