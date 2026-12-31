#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <initializer_list>

/**
    KOWANE Vox Clear の配色とロゴ (Issue #20)。
    NAGI EQ と同じ地 (#0c0c0e / パネル #121215) に、アクセントの朱 #ff7a5c
*/
namespace kowane::theme
{

inline const juce::Colour background{0xff0c0c0e};
inline const juce::Colour panel{0xff121215};
inline const juce::Colour control{0xff1b1b20};
inline const juce::Colour grid{0xff26262d};
inline const juce::Colour ink{0xffececef};
inline const juce::Colour dim{0xff8c8c96};
/** アクセント。BEFORE (その処理で削った分) と、操作の値 */
inline const juce::Colour accent{0xffff7a5c};

/** 画面を設計した大きさ。部品の位置はこの座標で決めて、今の幅に合わせて拡大する */
inline constexpr float designWidth = 1000.0f;
inline constexpr float designHeight = 440.0f;

inline juce::Font font (float size, float kerning = 0.0f)
{
    return juce::Font (juce::FontOptions (size)).withExtraKerningFactor (kerning);
}

namespace detail
{
inline void poly (juce::Path& p, std::initializer_list<juce::Point<float>> pts)
{
    bool first = true;
    for (auto pt : pts)
    {
        if (first)
            p.startNewSubPath (pt);
        else
            p.lineTo (pt);
        first = false;
    }
}
} // namespace detail

/** 印 (漢字「声」を丸い端の線で起こしたもの)。256 × 256 の座標。assets/kowane-vox-clear-symbol.svg と同じ形 */
inline juce::Path symbolPath()
{
    using detail::poly;
    juce::Path p;
    poly (p, {{56, 40}, {200, 40}});
    poly (p, {{128, 24}, {128, 80}});
    poly (p, {{84, 80}, {172, 80}});
    poly (p, {{200, 120}, {76, 120}, {76, 152}});
    p.cubicTo (76, 188, 64, 212, 40, 232);
    poly (p, {{200, 120}, {200, 164}, {76, 164}});
    return p;
}
inline constexpr float symbolStroke = 20.0f;

/** ロゴタイプ「KOWANE」。字の高さ 100 の座標で、幅は kowaneWidth。assets/kowane-vox-clear-wordmark.svg と同じ形 */
inline constexpr float kowaneWidth = 728.0f;
inline juce::Path kowanePath()
{
    using detail::poly;
    juce::Path p;
    poly (p, {{0, 0}, {0, 100}}); // K
    poly (p, {{60, 0}, {0, 60}});
    poly (p, {{22, 40}, {64, 100}});
    p.addEllipse (120, 0, 100, 100); // O
    poly (p, {{276, 0}, {300, 100}, {324, 0}, {348, 100}, {372, 0}}); // W
    poly (p, {{428, 100}, {463, 0}, {498, 100}}); // A
    poly (p, {{442, 62}, {484, 62}});
    poly (p, {{554, 100}, {554, 0}, {618, 100}, {618, 0}}); // N
    poly (p, {{728, 0}, {674, 0}, {674, 100}, {728, 100}}); // E
    poly (p, {{674, 50}, {720, 50}});
    return p;
}

/** ロゴタイプの下の小さな「VOX CLEAR」。字の高さ 100 の座標で、幅は voxClearWidth */
inline constexpr float voxClearWidth = 968.0f;
inline juce::Path voxClearPath()
{
    using detail::poly;
    juce::Path p;
    poly (p, {{0, 0}, {35, 100}, {70, 0}}); // V
    p.addEllipse (110, 0, 100, 100); // O
    poly (p, {{250, 0}, {316, 100}}); // X
    poly (p, {{316, 0}, {250, 100}});
    {
        // C: 右上 (45°) から反時計回りに右下 (-45°) まで
        const float cx = 468, cy = 50, r = 48;
        const float q = juce::MathConstants<float>::pi / 4;
        p.addCentredArc (cx, cy, r, r, 0.0f, q, -juce::MathConstants<float>::pi - q, true);
    }
    poly (p, {{560, 0}, {560, 100}, {614, 100}}); // L
    poly (p, {{724, 0}, {670, 0}, {670, 100}, {724, 100}}); // E
    poly (p, {{670, 50}, {716, 50}});
    poly (p, {{780, 100}, {815, 0}, {850, 100}}); // A
    poly (p, {{794, 62}, {836, 62}});
    {
        // R
        poly (p, {{906, 100}, {906, 0}, {942, 0}});
        p.addCentredArc (942, 26, 26, 26, 0.0f, 0.0f, juce::MathConstants<float>::pi, false);
        p.lineTo (906, 52);
        poly (p, {{930, 52}, {968, 100}});
    }
    return p;
}

} // namespace kowane::theme
