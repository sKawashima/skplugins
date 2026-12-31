#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/** NAGI EQ の配色とロゴ (Issue #4 で決めた「Mono night + 紫」) */
namespace nagi::theme
{

/**
    画面全体の拡大率。800 × 500 を等倍として、幅と高さの小さい方の比に合わせる。
    幅だけ広げても (既定の 900 × 500 など)、文字や点の大きさは変わらず、グラフが横に伸びる
*/
inline float uiScale (int editorWidth, int editorHeight)
{
    return juce::jlimit (0.8f, 2.4f, juce::jmin (editorWidth / 800.0f, editorHeight / 500.0f));
}

inline const juce::Colour background{0xff0c0c0e};
inline const juce::Colour panel{0xff121215};
inline const juce::Colour popup{0xff17171b};
inline const juce::Colour control{0xff1b1b20};
inline const juce::Colour ink{0xfff2f2f2};
inline const juce::Colour dim{0xff86868e};
inline const juce::Colour grid{0xff1f1f24};
inline const juce::Colour spectrum{0xff9a9aa6};
inline const juce::Colour preLine{0xff55555e};
/** テーマカラー。EQ カーブ、選んでいる操作、Q の棒 */
inline const juce::Colour accent{0xffa87bff};
inline const juce::Colour accentInk{0xff0c0c0e};

/** バンドの点の色。カーブの紫と競わないよう紫を外す。番号順に繰り返す */
/** 点の色。種類ごとに決める (並びは skp::dsp::BandType と同じ: HP・ローシェルフ・ベル・ハイシェルフ・LP) */
inline juce::Colour typeColour (int type)
{
    static const juce::Colour colours[] = {juce::Colour (0xfff2f2f2), juce::Colour (0xff7fd1ff),
                                           juce::Colour (0xffa87bff), juce::Colour (0xff8ef0c0),
                                           juce::Colour (0xffff8fb0)};
    return colours[juce::jlimit (0, 4, type)];
}

/** 印 (漢字「凪」の外側の形の中に水平線 2 本)。256 × 256 の座標。assets/nagi-eq-symbol.svg と同じ形 */
inline juce::Path symbolPath()
{
    juce::Path p;
    p.startNewSubPath (40, 216);
    p.cubicTo (62, 176, 72, 120, 72, 48);
    p.lineTo (176, 48);
    p.lineTo (176, 188);
    p.cubicTo (176, 204, 186, 212, 202, 212);
    p.lineTo (224, 212);
    p.startNewSubPath (100, 112);
    p.lineTo (150, 112);
    p.startNewSubPath (100, 160);
    p.lineTo (150, 160);
    return p;
}
inline constexpr float symbolStroke = 20.0f;

/**
    ロゴタイプ「NAGI EQ」(細い線、字間をとても広く)。字の高さ 100 の座標で、幅は wordmarkWidth。
    assets/nagi-eq-wordmark.svg と同じ形
*/
inline constexpr float wordmarkWidth = 756.0f;
inline constexpr float wordmarkStroke = 6.0f;

inline juce::Path wordmarkPath()
{
    using juce::MathConstants;
    juce::Path p;
    auto poly = [&p] (std::initializer_list<juce::Point<float>> pts, float dx)
    {
        bool first = true;
        for (auto pt : pts)
        {
            if (first)
                p.startNewSubPath (pt.x + dx, pt.y);
            else
                p.lineTo (pt.x + dx, pt.y);
            first = false;
        }
    };
    // N (0) / A (120) / G (246) / I (398) / E (546) / Q (656)。字間は字の高さの 0.56 倍
    poly ({{0, 100}, {0, 0}, {64, 100}, {64, 0}}, 0);
    poly ({{0, 100}, {35, 0}, {70, 100}}, 120);
    poly ({{14, 62}, {56, 62}}, 120);
    {
        // G: 右上 (時計の 1 時半) から反時計回りに、右の中ほど (3 時) まで。そこから中心へ横棒
        const float cx = 246 + 48, cy = 50, r = 48;
        p.startNewSubPath (cx + r * std::cos (MathConstants<float>::pi / 4),
                           cy - r * std::sin (MathConstants<float>::pi / 4));
        p.addCentredArc (cx, cy, r, r, 0.0f, MathConstants<float>::pi / 4,
                         MathConstants<float>::pi / 2 - 2 * MathConstants<float>::pi);
        p.lineTo (cx + 4, cy);
    }
    poly ({{0, 0}, {0, 100}}, 398);
    poly ({{54, 0}, {0, 0}, {0, 100}, {54, 100}}, 546);
    poly ({{0, 50}, {46, 50}}, 546);
    p.addEllipse (656, 0, 100, 100);
    poly ({{62, 66}, {100, 104}}, 656);
    return p;
}

} // namespace nagi::theme
