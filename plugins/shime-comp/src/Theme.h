#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>

/**
    SHIME Comp の配色とロゴ (Issue #36 の画面の案 A「VU panel」と、Link スイッチの案)。
    モードごとにアクセントの色を変え、Link で自動で足す分は黄色で示す
*/
namespace shime::theme
{

inline const juce::Colour background{0xff17181c};
inline const juce::Colour panel{0xff1a1c22};
inline const juce::Colour control{0xff24262e};
inline const juce::Colour track{0xff30323b};
inline const juce::Colour ink{0xffe8e9ee};
inline const juce::Colour dim{0xff8d909c};
/** Link と、Link が自動で足した分 */
inline const juce::Colour link{0xfff0c060};
/** VU の文字盤と針 */
inline const juce::Colour vuFace{0xffe9e1cc};
inline const juce::Colour vuInk{0xff222222};
inline const juce::Colour vuRed{0xffc0392b};

/** モードのアクセント (2A / 3A / 76 / 76 All) */
inline const std::array<juce::Colour, 4> modeAccent{juce::Colour{0xff5b8def}, juce::Colour{0xff4fb6a5},
                                                    juce::Colour{0xffd8a23a}, juce::Colour{0xffe4574a}};

/** 画面を設計した大きさ。部品の位置はこの座標で決めて、今の幅に合わせて拡大する */
inline constexpr float designWidth = 760.0f;
inline constexpr float designHeight = 400.0f;

inline juce::Font font (float size, float kerning = 0.0f)
{
    return juce::Font (juce::FontOptions (size)).withExtraKerningFactor (kerning);
}

/** 印 (締)。256 × 256 の座標、線の太さ 20・端は丸め。assets/shime-comp-symbol.svg と同じ形 */
inline juce::Path symbolPath()
{
    return juce::Drawable::parseSVGPath ("M76 32 L44 80 L84 92 L44 144 L96 144 M70 144 L70 228 M124 56 L216 56 "
                                         "M132 232 L132 116 L208 116 L208 196 C208 208 200 212 188 212 M170 80 L170 236");
}
inline constexpr float symbolStroke = 20.0f;

/** ロゴタイプ「SHIME COMP」。字の高さ 100 の座標で、幅は wordmarkWidth。線の太さ 6・端は四角。assets/shime-comp-wordmark.svg と同じ形 */
inline constexpr float wordmarkWidth = 1196.0f;
inline juce::Path wordmarkPath()
{
    auto p = juce::Drawable::parseSVGPath (
        "M54 12 C46 2 36 0 28 0 C12 0 2 10 2 24 C2 40 16 46 30 50 C46 54 58 60 58 76 C58 92 46 100 30 100 C18 100 8 96 0 86 "
        "M118 0 L118 100 M182 0 L182 100 M118 50 L182 50 M242 0 L242 100 M302 100 L302 0 L342 64 L382 0 L382 100 "
        "M496 0 L442 0 L442 100 L496 100 M442 50 L488 50 M713.94 16.06 A48 48 0 1 0 713.94 83.94 "
        "M920 100 L920 0 L960 64 L1000 0 L1000 100 M1060 100 L1060 0 L1096 0 A26 26 0 0 1 1096 52 L1060 52");
    p.addEllipse (760.0f, 0.0f, 100.0f, 100.0f);
    return p;
}
inline constexpr float wordmarkStroke = 6.0f;

} // namespace shime::theme
