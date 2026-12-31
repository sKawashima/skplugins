#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// GIF の透明な部分の後ろに敷く、拍に合わせて動く虹色 (Issue #7)
namespace rainbow
{

// 保存する値なので、番号を変えない (getStateInformation に int で書く)
enum class Mode
{
    off = 0,
    hue = 1,  // R1: 全面の単色が色相を回る
    flow = 2, // R2: 虹のグラデーションが横に流れる
    spin = 3, // R3: 中心から虹が回転する
};

inline constexpr Mode defaultMode = Mode::hue;

// クリックで切り替える順: R1 → R2 → R3 → Off → R1
Mode next (Mode mode);
Mode fromInt (int value);

// phase (0 以上 1 未満) は 1 周のどこにいるか。off のときは何も描かない
void paint (juce::Graphics& g, juce::Rectangle<float> area, Mode mode, double phase);

} // namespace rainbow
