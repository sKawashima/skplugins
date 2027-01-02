#pragma once

namespace skp::ui
{

/**
    部品を描く倍率 (設計の幅に対する、エディターの幅の倍率)。下限は 0.5。

    c を含む AudioProcessorEditor の幅から求める。見つからなければ一番外の部品の幅から求める。
    一番外の部品は使わない: VST3 でホストが表示の倍率 (Windows の 150% など) を掛けると、
    一番外の部品はその倍率ぶん広くなる一方、エディターの中ではすでに倍率が変換として掛かっているので、
    文字や線が二重に大きくなる (Issue #49)
*/
float editorScale (const juce::Component& c, float designWidth);

} // namespace skp::ui
