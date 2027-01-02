#pragma once

#include "Weathers.h"

#include <juce_gui_basics/juce_gui_basics.h>

/**
    SORA Reverb の配色とロゴ (Issue #48 の画面の案 A「夜空」)。
    色は天気ごとに変わる: 背景の空のグラデーション (skyTop → skyBottom) とアクセント。
    ほかの色 (文字の淡い色・パネル・線) は、天気の色から画面の案と同じ式で混ぜて作る
*/
namespace sora::theme
{

/** 画面を設計した大きさ。部品の位置はこの座標で決めて、今の幅に合わせて拡大する */
inline constexpr float designWidth = 900.0f;
inline constexpr float designHeight = 580.0f;

/** いつも同じ、明るい文字の色 */
inline const juce::Colour ink{0xfff1f3f8};

struct Colours
{
    juce::Colour skyTop, skyBottom, accent, accentInk;
    juce::Colour dim;   // 淡い文字: #9aa0b0 にアクセントを 2 割
    juce::Colour panel; // 左の列・つまみの地: 空の下の色に白を 1 割強
    juce::Colour line;  // 線・つまみの溝: 空の上の色に #8a90a0 を 3 割半
};

inline Colours coloursFor (const Palette& p)
{
    Colours c;
    c.skyTop = juce::Colour (p.skyTop);
    c.skyBottom = juce::Colour (p.skyBottom);
    c.accent = juce::Colour (p.accent);
    c.accentInk = juce::Colour (p.accentInk);
    c.dim = juce::Colour (0xff9aa0b0).interpolatedWith (c.accent, 0.2f);
    c.panel = c.skyBottom.interpolatedWith (juce::Colours::white, 0.12f);
    c.line = c.skyTop.interpolatedWith (juce::Colour (0xff8a90a0), 0.35f);
    return c;
}

inline juce::Font font (float size, bool bold = false, float kerning = 0.0f)
{
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain)).withExtraKerningFactor (kerning);
}

/** 印 (漢字「空」。工の下の横線が、短くなりながら 2 回くり返す)。256 × 256 の座標。assets/sora-reverb-symbol.svg と同じ形 */
inline juce::Path symbolPath()
{
    juce::Path p;
    for (auto* d : {"M128 14 L128 34", "M44 80 L44 54 L212 54 L212 80", "M104 80 C100 98 88 112 66 122",
                    "M152 80 C156 96 170 110 192 118", "M76 150 L180 150", "M128 150 L128 194", "M40 194 L216 194",
                    "M72 222 L184 222", "M108 246 L148 246"})
        p.addPath (juce::Drawable::parseSVGPath (d));
    return p;
}
/** 印の線の太さ (256 × 256 の座標で。端は丸) */
inline constexpr float symbolStroke = 20.0f;

/** ロゴタイプ「SORA」。字の高さ 100 の座標。assets/sora-reverb-wordmark.svg と同じ形 */
inline juce::Path soraPath()
{
    juce::Path p;
    p.addPath (juce::Drawable::parseSVGPath (
        "M56 12 C48 4 40 0 30 0 C14 0 4 10 4 26 C4 42 18 46 30 50 C46 54 60 58 60 76 C60 92 48 100 30 100 C18 100 8 96 0 88"));
    p.addEllipse (116.0f, 0.0f, 100.0f, 100.0f);
    p.addPath (juce::Drawable::parseSVGPath ("M272 100 L272 0 L308 0 A26 26 0 0 1 308 52 L272 52"));
    p.addPath (juce::Drawable::parseSVGPath ("M296 52 L334 100"));
    p.addPath (juce::Drawable::parseSVGPath ("M390 100 L425 0 L460 100"));
    p.addPath (juce::Drawable::parseSVGPath ("M404 62 L446 62"));
    return p;
}
inline constexpr float soraStroke = 8.0f;

/** ロゴタイプの下の小さな「REVERB」。字の高さ 100 の座標 */
inline juce::Path reverbPath()
{
    juce::Path p;
    for (auto* d : {"M0 100 L0 0 L36 0 A26 26 0 0 1 36 52 L0 52", "M24 52 L62 100", "M172 0 L118 0 L118 100 L172 100",
                    "M118 50 L164 50", "M228 0 L263 100 L298 0", "M408 0 L354 0 L354 100 L408 100", "M354 50 L400 50",
                    "M464 100 L464 0 L500 0 A26 26 0 0 1 500 52 L464 52", "M488 52 L526 100",
                    "M582 100 L582 0 L614 0 A25 25 0 0 1 614 50 L582 50", "M582 50 L618 50 A25 25 0 0 1 618 100 L582 100"})
        p.addPath (juce::Drawable::parseSVGPath (d));
    return p;
}
inline constexpr float reverbStroke = 16.0f;

} // namespace sora::theme
