#pragma once

/**
    パラメータの ID (Issue #20 で決めたもの。バージョンは 1)。
    リリース後に変えると、保存済みのセッションの値が戻らなくなる (docs/plugin-formats.md)
*/
namespace kowane::param
{

inline constexpr int version = 1;

inline constexpr const char* hpOn = "hp_on";
inline constexpr const char* hpFreq = "hp_freq";
inline constexpr const char* gateOn = "gate_on";
inline constexpr const char* gateThreshold = "gate_threshold";
inline constexpr const char* deessOn = "deess_on";
inline constexpr const char* deessAmount = "deess_amount";
inline constexpr const char* compOn = "comp_on";
inline constexpr const char* compPeakReduction = "comp_peak_reduction";
inline constexpr const char* compAutoGain = "comp_auto_gain";
inline constexpr const char* outputGain = "output_gain";

} // namespace kowane::param
