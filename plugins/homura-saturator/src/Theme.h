#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/**
    HOMURA Saturator の配色とロゴ (Issue #35)。
    暖色の暗い地 (#1f140e / パネル #2a1b13) に、アクセントの琥珀 #ff8a3d
*/
namespace homura::theme
{

inline const juce::Colour background{0xff1f140e};
inline const juce::Colour panel{0xff2a1b13};
/** ノブの地の円・目盛りの線 */
inline const juce::Colour line{0xff3a271c};
inline const juce::Colour ink{0xfff3e6dc};
inline const juce::Colour dim{0xffa88f7f};
/** アクセント。歪ませた後の音、新しく生まれた成分、操作の値 */
inline const juce::Colour accent{0xffff8a3d};
/** 倍音バーの偶数倍音 (奇数倍音は accent) */
inline const juce::Colour accentLight{0xffffb070};

/** 画面を設計した大きさ。部品の位置はこの座標で決めて、今の幅に合わせて拡大する */
inline constexpr float designWidth = 900.0f;
inline constexpr float designHeight = 480.0f;

inline juce::Font font (float size, float kerning = 0.0f, bool bold = false)
{
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain)).withExtraKerningFactor (kerning);
}

/** 印 (漢字「焔」。偏の「火」と「臼」の中の線を、頭の丸くつぶれた波にしたもの)。256 × 256 の座標。assets/homura-saturator-symbol.svg と同じ形 */
inline juce::Path symbolPath()
{
    juce::Path p;
    p.addPath (juce::Drawable::parseSVGPath ("M34 98 L46 128"));
    p.addPath (juce::Drawable::parseSVGPath ("M100 94 L90 122"));
    p.addPath (juce::Drawable::parseSVGPath ("M68 32 C56 48 56 60 68 76 C80 92 80 104 68 120 L68 146 C68 178 54 204 30 224"));
    p.addPath (juce::Drawable::parseSVGPath ("M76 164 L102 196"));
    p.addPath (juce::Drawable::parseSVGPath ("M160 30 C154 52 142 68 124 82"));
    p.addPath (juce::Drawable::parseSVGPath ("M156 54 L216 54 C214 74 206 88 192 100"));
    p.addPath (juce::Drawable::parseSVGPath ("M136 124 L136 222 L226 222 L226 124"));
    p.addPath (juce::Drawable::parseSVGPath ("M181 128 C171 142 171 152 181 166 C191 180 191 190 181 204"));
    return p;
}
/** 印の線の太さ (256 × 256 の座標で。端は丸) */
inline constexpr float symbolStroke = 20.0f;

/** ロゴタイプ「HOMURA」。字の高さ 100 の座標で、幅は homuraWidth。assets/homura-saturator-wordmark.svg と同じ形 */
inline juce::Path homuraPath()
{
    juce::Path p;
    p.addPath (juce::Drawable::parseSVGPath ("M0 0 L0 100"));
    p.addPath (juce::Drawable::parseSVGPath ("M64 0 L64 100"));
    p.addPath (juce::Drawable::parseSVGPath ("M0 50 L64 50"));
    p.addEllipse (120.0f, 0.0f, 100.0f, 100.0f);
    p.addPath (juce::Drawable::parseSVGPath ("M276 100 L276 0 L316 64 L356 0 L356 100"));
    p.addPath (juce::Drawable::parseSVGPath ("M412 0 L412 68 A32 32 0 0 0 476 68 L476 0"));
    p.addPath (juce::Drawable::parseSVGPath ("M532 100 L532 0 L568 0 A26 26 0 0 1 568 52 L532 52"));
    p.addPath (juce::Drawable::parseSVGPath ("M556 52 L594 100"));
    p.addPath (juce::Drawable::parseSVGPath ("M650 100 L685 0 L720 100"));
    p.addPath (juce::Drawable::parseSVGPath ("M664 62 L706 62"));
    return p;
}
inline constexpr float homuraWidth = 720.0f;
/** 「HOMURA」の線の太さ (字の高さ 100 の座標で。端は角) */
inline constexpr float homuraStroke = 8.0f;

/** ロゴタイプの下の小さな「SATURATOR」。字の高さ 100 の座標で、幅は saturatorWidth */
inline juce::Path saturatorPath()
{
    juce::Path p;
    p.addPath (juce::Drawable::parseSVGPath ("M56 12 C48 4 40 0 30 0 C14 0 4 10 4 26 C4 42 18 46 30 50 C46 54 60 58 60 76 C60 92 48 100 30 100 C18 100 8 96 0 88"));
    p.addPath (juce::Drawable::parseSVGPath ("M116 100 L151 0 L186 100"));
    p.addPath (juce::Drawable::parseSVGPath ("M130 62 L172 62"));
    p.addPath (juce::Drawable::parseSVGPath ("M242 0 L306 0"));
    p.addPath (juce::Drawable::parseSVGPath ("M274 0 L274 100"));
    p.addPath (juce::Drawable::parseSVGPath ("M362 0 L362 68 A32 32 0 0 0 426 68 L426 0"));
    p.addPath (juce::Drawable::parseSVGPath ("M482 100 L482 0 L518 0 A26 26 0 0 1 518 52 L482 52"));
    p.addPath (juce::Drawable::parseSVGPath ("M506 52 L544 100"));
    p.addPath (juce::Drawable::parseSVGPath ("M600 100 L635 0 L670 100"));
    p.addPath (juce::Drawable::parseSVGPath ("M614 62 L656 62"));
    p.addPath (juce::Drawable::parseSVGPath ("M726 0 L790 0"));
    p.addPath (juce::Drawable::parseSVGPath ("M758 0 L758 100"));
    p.addEllipse (846.0f, 0.0f, 100.0f, 100.0f);
    p.addPath (juce::Drawable::parseSVGPath ("M1002 100 L1002 0 L1038 0 A26 26 0 0 1 1038 52 L1002 52"));
    p.addPath (juce::Drawable::parseSVGPath ("M1026 52 L1064 100"));
    return p;
}
inline constexpr float saturatorWidth = 1064.0f;
/** 「SATURATOR」の線の太さ (字の高さ 100 の座標で) */
inline constexpr float saturatorStroke = 16.0f;

} // namespace homura::theme
