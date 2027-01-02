#pragma once

/**
    パラメータの ID (Issue #35 で決めたもの。バージョン 1)。
    DAW が保存済みのセッションから値を探すのに使うので、リリース後に変えない (docs/plugin-formats.md)
*/
namespace homura::param
{
inline constexpr int version = 1;

inline constexpr const char* drive = "drive";
inline constexpr const char* character = "character";
inline constexpr const char* outputGain = "output_gain";
inline constexpr const char* link = "link";

/** Drive: 歪みに入れる前に持ち上げる量 (dB) */
inline constexpr float driveMinDb = 0.0f, driveMaxDb = 24.0f, driveDefaultDb = 6.0f;
/** Character: 0 = Analog (トランジスタ・卓風)、100 = Tube (真空管風) (%) */
inline constexpr float characterDefault = 50.0f;
/** Output (dB) */
inline constexpr float outputMinDb = -12.0f, outputMaxDb = 12.0f, outputDefaultDb = 0.0f;
/** LINK: 初期 ON */
inline constexpr bool linkDefault = true;
} // namespace homura::param
