#pragma once

/**
    パラメータの ID (Issue #36 で決めたもの。バージョンは 1)。
    リリース後に変えると、保存済みのセッションの値が戻らなくなる (docs/plugin-formats.md)
*/
namespace shime::param
{

inline constexpr int version = 1;

/** 2A / 3A / 76 / 76 All (並びは shime::dsp::Mode と同じ。保存するので並びを変えない) */
inline constexpr const char* mode = "mode";
/** 0–100、初期値 40。CLA-2A の Peak Reduction と同じ目盛り */
inline constexpr const char* reduction = "reduction";
/** -18〜+18 dB、初期値 0 dB */
inline constexpr const char* output = "output";
/** 初期値はオン */
inline constexpr const char* link = "link";
/** 初期値はオフ */
inline constexpr const char* transformer = "transformer";

inline constexpr float outputMinDb = -18.0f, outputMaxDb = 18.0f;
inline constexpr float defaultReduction = 40.0f;

} // namespace shime::param
