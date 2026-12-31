#pragma once

#include <juce_data_structures/juce_data_structures.h>

#include <atomic>

namespace nagi
{

/** プラグインの状態に保存する、表示の設定の名前 */
namespace ui_state
{
inline const juce::Identifier analyzerMode{"uiAnalyzerMode"};
inline const juce::Identifier rangeIndex{"uiRangeIndex"};
inline const juce::Identifier peakHold{"uiPeakHold"};
inline const juce::Identifier width{"uiWidth"};
inline const juce::Identifier height{"uiHeight"};
} // namespace ui_state

/**
    表示の設定 (アナライザーの表示・縦軸の範囲・Peak hold・画面の大きさ)。

    UI は parameters.state を直接書き換えず、ここに書く。状態の保存 (getStateInformation) と
    読み込み (setStateInformation) はホストがメッセージスレッド以外から呼ぶことがあり、
    UI がツリーを書き換えている最中にツリーを写すと壊れることがあるため
*/
struct UiSettings
{
    static constexpr int defaultAnalyzerMode = 2; // Both
    static constexpr int defaultRangeIndex = 2;   // ±30 dB (EqGraph の rangeChoices の番号)
    static constexpr int defaultWidth = 900, defaultHeight = 500;

    std::atomic<int> analyzerMode{defaultAnalyzerMode};
    std::atomic<int> rangeIndex{defaultRangeIndex};
    std::atomic<bool> peakHold{true};
    std::atomic<int> width{defaultWidth}, height{defaultHeight};

    /** 保存する状態 (ツリーの写し) に書き込む */
    void writeTo (juce::ValueTree& tree) const
    {
        tree.setProperty (ui_state::analyzerMode, analyzerMode.load(), nullptr);
        tree.setProperty (ui_state::rangeIndex, rangeIndex.load(), nullptr);
        tree.setProperty (ui_state::peakHold, peakHold.load(), nullptr);
        tree.setProperty (ui_state::width, width.load(), nullptr);
        tree.setProperty (ui_state::height, height.load(), nullptr);
    }

    /** 読み込んだ状態から読む。無い値は既定に戻す */
    void readFrom (const juce::ValueTree& tree)
    {
        analyzerMode =
            juce::jlimit (0, 2, static_cast<int> (tree.getProperty (ui_state::analyzerMode, defaultAnalyzerMode)));
        rangeIndex = juce::jlimit (0, 2, static_cast<int> (tree.getProperty (ui_state::rangeIndex, defaultRangeIndex)));
        peakHold = static_cast<bool> (tree.getProperty (ui_state::peakHold, true));
        width = static_cast<int> (tree.getProperty (ui_state::width, defaultWidth));
        height = static_cast<int> (tree.getProperty (ui_state::height, defaultHeight));
    }
};

} // namespace nagi
