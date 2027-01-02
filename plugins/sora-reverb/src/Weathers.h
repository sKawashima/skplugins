#pragma once

#include "Parameters.h"

#include <array>
#include <cstdint>
#include <string_view>

/**
    天気 (プリセット)。Issue #48 で決めた 38 種。名前は日本語のローマ字、意味は画面に出す英語。
    天気が変えるのは Character・Shape・細かいつまみ・X。Mix・Freeze・Sync は変えない (Issue #48)。
    X は、細かいつまみの値に xDelta × X を上乗せする (端で止める)。パラメータ同士は書き換えない
*/
namespace sora
{

struct Palette
{
    std::uint32_t skyTop;    // 背景のグラデーションの上 (ARGB)
    std::uint32_t skyBottom; // 背景のグラデーションの下
    std::uint32_t accent;    // つまみ・選んだものの色
    std::uint32_t accentInk; // アクセントの上に置く文字の色
};

struct Weather
{
    const char* name;
    const char* meaning;
    int character; // param::Character
    int shape;     // param::Shape
    std::array<float, param::numKnobs> values;
    std::array<float, param::numKnobs> xDelta; // X が 100 % のときに上乗せする量
    float xStart;                              // 天気を選んだときの X (%)
    Palette palette;
};

// 値の並び: Predelay (ms), Feedback, Size, Decay (s), Diffusion, Darkness, Motion, Shimmer, Deep (%), Low Cut, High Cut (Hz)
inline constexpr std::array<Weather, 38> weathers{{
    {"Yoake", "Daybreak", 1, 0, {20.0f, 0.0f, 60.0f, 2.6f, 75.0f, 35.0f, 15.0f, 15.0f, 0.0f, 120.0f, 10000.0f},
     {10.0f, 0.0f, 20.0f, 1.5f, 10.0f, -20.0f, 10.0f, 20.0f, 0.0f, 0.0f, 4000.0f}, 0.0f, {0xff4a3558, 0xff120c1c, 0xfff7c6a3, 0xff2a1408}}, // 夜明け: A soft hall with a faint octave that slowly brightens
    {"Asayake", "Morning glow", 1, 0, {20.0f, 0.0f, 55.0f, 2.2f, 70.0f, 35.0f, 20.0f, 10.0f, 0.0f, 120.0f, 10000.0f},
     {10.0f, 0.0f, 20.0f, 1.5f, 10.0f, -20.0f, 15.0f, 15.0f, 0.0f, 0.0f, 4000.0f}, 0.0f, {0xff5a2a3a, 0xff160d1c, 0xffffb38a, 0xff2a1206}}, // 朝焼け: Warm and bright, opening wide
    {"Hidamari", "A warm patch of sunlight", 0, 0, {10.0f, 0.0f, 40.0f, 1.2f, 50.0f, 45.0f, 10.0f, 0.0f, 10.0f, 120.0f, 9000.0f},
     {5.0f, 0.0f, 20.0f, 1.0f, 15.0f, 10.0f, 5.0f, 0.0f, 15.0f, 0.0f, -1000.0f}, 0.0f, {0xff5a4a2a, 0xff171208, 0xffffd68a, 0xff2a1c04}}, // 陽だまり: Small, warm and close, with a soft low glow
    {"Komorebi", "Sunlight through leaves", 0, 0, {60.0f, 15.0f, 45.0f, 1.4f, 30.0f, 25.0f, 10.0f, 0.0f, 0.0f, 150.0f, 12000.0f},
     {30.0f, 15.0f, 20.0f, 1.0f, -20.0f, 0.0f, 10.0f, 0.0f, 0.0f, 0.0f, 2000.0f}, 50.0f, {0xff2f4a34, 0xff0b140d, 0xffd8f0a0, 0xff18240a}}, // 木漏れ日: Sparse, dappled reflections with a light flicker of repeats
    {"Kagerou", "Heat haze", 2, 0, {15.0f, 0.0f, 60.0f, 3.0f, 80.0f, 30.0f, 60.0f, 0.0f, 0.0f, 150.0f, 11000.0f},
     {10.0f, 0.0f, 10.0f, 1.0f, 0.0f, 0.0f, 30.0f, 0.0f, 0.0f, 0.0f, 0.0f}, 40.0f, {0xff5a4026, 0xff170f08, 0xffffcf7a, 0xff2a1a04}}, // 陽炎: The tail wavers and bends
    {"Yuuyake", "Sunset", 1, 0, {25.0f, 0.0f, 70.0f, 4.5f, 85.0f, 35.0f, 25.0f, 45.0f, 0.0f, 150.0f, 11000.0f},
     {10.0f, 0.0f, 15.0f, 2.0f, 5.0f, 10.0f, 15.0f, 25.0f, 0.0f, 0.0f, -1000.0f}, 30.0f, {0xff6a3a24, 0xff1a0e0a, 0xffffb870, 0xff2a1404}}, // 夕焼け: A golden octave rising out of a wide tail
    {"Akanezora", "Deep red evening sky", 1, 0, {28.0f, 0.0f, 65.0f, 3.2f, 75.0f, 50.0f, 20.0f, 0.0f, 25.0f, 130.0f, 8000.0f},
     {15.0f, 0.0f, 20.0f, 2.5f, 10.0f, 20.0f, 15.0f, 0.0f, 20.0f, 0.0f, -3000.0f}, 0.0f, {0xff6a2d24, 0xff1a0c0a, 0xffff9a6a, 0xff2a0e04}}, // 茜空: Deep, warm and long, with a low undertone
    {"Yuugure", "Dusk", 2, 1, {40.0f, 0.0f, 60.0f, 2.5f, 80.0f, 45.0f, 25.0f, 0.0f, 0.0f, 150.0f, 9000.0f},
     {40.0f, 0.0f, 15.0f, 1.5f, 10.0f, 10.0f, 20.0f, 0.0f, 10.0f, 0.0f, -2000.0f}, 30.0f, {0xff3f2f5e, 0xff110c1d, 0xffc9a6ff, 0xff1a0d30}}, // 夕暮れ: Swells in slowly out of a blur, then stops
    {"Niji", "Rainbow", 1, 0, {25.0f, 0.0f, 70.0f, 3.5f, 85.0f, 25.0f, 45.0f, 35.0f, 0.0f, 150.0f, 14000.0f},
     {10.0f, 0.0f, 20.0f, 3.0f, 10.0f, -15.0f, 30.0f, 25.0f, 0.0f, 0.0f, 4000.0f}, 0.0f, {0xff3b2d5c, 0xff0f0b1d, 0xffff9ee0, 0xff2a0820}}, // 虹: Bright and shifting, with an octave shimmer
    {"Kirisame", "Fine misty rain", 0, 0, {10.0f, 0.0f, 35.0f, 1.2f, 60.0f, 45.0f, 10.0f, 0.0f, 0.0f, 180.0f, 9000.0f},
     {5.0f, 0.0f, 25.0f, 1.5f, 30.0f, 10.0f, 10.0f, 0.0f, 0.0f, 0.0f, -2000.0f}, 0.0f, {0xff2f4457, 0xff0b1219, 0xff9ec6e0, 0xff08141d}}, // 霧雨: Fine, dense and short
    {"Harusame", "Gentle spring rain", 1, 0, {15.0f, 0.0f, 50.0f, 2.0f, 65.0f, 40.0f, 20.0f, 0.0f, 0.0f, 140.0f, 10000.0f},
     {10.0f, 0.0f, 25.0f, 2.0f, 20.0f, 10.0f, 15.0f, 0.0f, 0.0f, 0.0f, -2000.0f}, 0.0f, {0xff2f5a4e, 0xff0b1814, 0xff9fe6c4, 0xff06201a}}, // 春雨: Soft and smooth
    {"Tsuyu", "The rainy season", 2, 0, {25.0f, 0.0f, 65.0f, 4.0f, 85.0f, 60.0f, 30.0f, 0.0f, 20.0f, 160.0f, 7000.0f},
     {15.0f, 0.0f, 20.0f, 3.0f, 10.0f, 20.0f, 25.0f, 0.0f, 15.0f, 0.0f, -3000.0f}, 50.0f, {0xff2e4a45, 0xff0a1614, 0xff8fcfb8, 0xff05201a}}, // 梅雨: Humid, dark and long, heavy underneath
    {"Yuudachi", "Sudden evening shower", 0, 0, {6.0f, 0.0f, 45.0f, 1.6f, 55.0f, 40.0f, 15.0f, 0.0f, 0.0f, 120.0f, 11000.0f},
     {5.0f, 0.0f, 35.0f, 2.5f, 25.0f, 5.0f, 10.0f, 0.0f, 10.0f, 0.0f, 2000.0f}, 0.0f, {0xff2b3448, 0xff0a0e18, 0xff8fa8ff, 0xff0a1030}}, // 夕立: A big room that bursts open
    {"Niwakaame", "Passing shower", 0, 2, {0.0f, 0.0f, 65.0f, 1.0f, 70.0f, 30.0f, 5.0f, 0.0f, 0.0f, 100.0f, 12000.0f},
     {0.0f, 0.0f, 25.0f, 0.8f, 20.0f, -10.0f, 0.0f, 0.0f, 10.0f, 0.0f, 0.0f}, 40.0f, {0xff3b4652, 0xff0f1317, 0xffe6eef5, 0xff11161a}}, // にわか雨: A dense burst, cut short
    {"Tenkiame", "Rain while the sun shines", 1, 0, {15.0f, 0.0f, 55.0f, 3.0f, 70.0f, 20.0f, 20.0f, 40.0f, 0.0f, 120.0f, 14000.0f},
     {10.0f, 0.0f, 15.0f, 2.0f, 10.0f, -10.0f, 25.0f, 25.0f, 0.0f, 0.0f, 3000.0f}, 0.0f, {0xff1f4f8a, 0xff07142a, 0xffbfe6ff, 0xff041525}}, // 天気雨: Bright sparkle out of nowhere
    {"Doshaburi", "Pouring rain", 1, 0, {10.0f, 0.0f, 80.0f, 4.0f, 95.0f, 45.0f, 15.0f, 0.0f, 20.0f, 100.0f, 9000.0f},
     {5.0f, 0.0f, 15.0f, 3.0f, 5.0f, 10.0f, 10.0f, 0.0f, 25.0f, 0.0f, -2000.0f}, 30.0f, {0xff263040, 0xff080b12, 0xff7f9cff, 0xff080c28}}, // 土砂降り: Dense, heavy and long, with a low roar
    {"Mizore", "Sleet", 0, 0, {8.0f, 0.0f, 40.0f, 1.3f, 45.0f, 15.0f, 10.0f, 10.0f, 0.0f, 200.0f, 14000.0f},
     {5.0f, 0.0f, 20.0f, 1.0f, 20.0f, -10.0f, 10.0f, 10.0f, 0.0f, 0.0f, 3000.0f}, 0.0f, {0xff2c4a5c, 0xff08141c, 0xffb8f0ff, 0xff05202a}}, // みぞれ: Cold, bright and close
    {"Amaoto", "The sound of rain", 0, 0, {180.0f, 40.0f, 45.0f, 1.8f, 50.0f, 50.0f, 15.0f, 0.0f, 0.0f, 150.0f, 7000.0f},
     {60.0f, 25.0f, 20.0f, 1.5f, 20.0f, 10.0f, 15.0f, 0.0f, 0.0f, 0.0f, -2000.0f}, 30.0f, {0xff2f4050, 0xff0a1016, 0xffa8d0f0, 0xff08141d}}, // 雨音: Close drops that repeat and fade
    {"Ukigumo", "Drifting clouds", 1, 0, {18.0f, 0.0f, 60.0f, 2.6f, 80.0f, 40.0f, 20.0f, 0.0f, 0.0f, 120.0f, 9000.0f},
     {10.0f, 0.0f, 20.0f, 2.0f, 15.0f, 20.0f, 10.0f, 0.0f, 0.0f, 0.0f, -3000.0f}, 0.0f, {0xff3a4f6e, 0xff0e1522, 0xffbcd3ef, 0xff0c1624}}, // 浮雲: Light and diffuse
    {"Kumorizora", "Overcast sky", 0, 0, {12.0f, 0.0f, 45.0f, 1.8f, 65.0f, 60.0f, 15.0f, 0.0f, 10.0f, 150.0f, 7000.0f},
     {5.0f, 0.0f, 20.0f, 1.5f, 15.0f, 20.0f, 10.0f, 0.0f, 10.0f, 0.0f, -2000.0f}, 50.0f, {0xff3b4046, 0xff111316, 0xffc6ccd4, 0xff15181c}}, // 曇り空: Soft, dull and muted
    {"Nyuudougumo", "Towering summer cloud", 1, 0, {35.0f, 0.0f, 85.0f, 5.5f, 85.0f, 40.0f, 15.0f, 0.0f, 40.0f, 100.0f, 10000.0f},
     {20.0f, 0.0f, 15.0f, 3.0f, 5.0f, 10.0f, 10.0f, 0.0f, 25.0f, 0.0f, -2000.0f}, 30.0f, {0xff3a4a6a, 0xff0c1120, 0xfff0f4ff, 0xff0c1624}}, // 入道雲: Huge and heavy, rising from the low end
    {"Hikoukigumo", "Contrail", 1, 1, {320.0f, 45.0f, 60.0f, 3.0f, 75.0f, 30.0f, 15.0f, 0.0f, 0.0f, 120.0f, 11000.0f},
     {120.0f, 25.0f, 20.0f, 2.0f, 10.0f, -10.0f, 15.0f, 0.0f, 0.0f, 0.0f, 2000.0f}, 0.0f, {0xff3a4a62, 0xff0e131c, 0xffd8e8ff, 0xff0c1624}}, // 飛行機雲: A long line that swells in, then trails off in echoes
    {"Kasumi", "Spring haze", 2, 0, {25.0f, 0.0f, 75.0f, 4.2f, 90.0f, 45.0f, 40.0f, 0.0f, 0.0f, 150.0f, 8000.0f},
     {15.0f, 0.0f, 20.0f, 3.0f, 10.0f, 15.0f, 30.0f, 0.0f, 0.0f, 0.0f, -2000.0f}, 0.0f, {0xff4d3f66, 0xff140f1e, 0xffd4bfff, 0xff180f2a}}, // 霞: Soft blur with slow movement
    {"Asagiri", "Morning fog", 2, 0, {60.0f, 0.0f, 80.0f, 5.0f, 100.0f, 55.0f, 30.0f, 0.0f, 10.0f, 200.0f, 6000.0f},
     {30.0f, 0.0f, 15.0f, 3.0f, 0.0f, 20.0f, 25.0f, 0.0f, 10.0f, 0.0f, -2000.0f}, 30.0f, {0xff45505a, 0xff12171b, 0xffd9e2ea, 0xff11161a}}, // 朝霧: Dense and distant
    {"Kaminari", "Thunder", 1, 2, {0.0f, 0.0f, 85.0f, 1.2f, 60.0f, 35.0f, 0.0f, 0.0f, 60.0f, 60.0f, 10000.0f},
     {0.0f, 0.0f, 15.0f, 1.0f, 20.0f, 10.0f, 0.0f, 0.0f, 30.0f, 0.0f, -2000.0f}, 0.0f, {0xff2a2030, 0xff0a070e, 0xffff8a5c, 0xff2a0e04}}, // 雷: A huge low boom, cut dead
    {"Inazuma", "Lightning", 0, 2, {0.0f, 0.0f, 55.0f, 0.6f, 40.0f, 15.0f, 0.0f, 20.0f, 0.0f, 120.0f, 14000.0f},
     {0.0f, 0.0f, 25.0f, 0.6f, 30.0f, -10.0f, 0.0f, 20.0f, 0.0f, 0.0f, 0.0f}, 30.0f, {0xff2e2450, 0xff0b0818, 0xffffe066, 0xff241c00}}, // 稲妻: A snappy, bright flash that cuts off
    {"Arashi", "Storm", 2, 1, {20.0f, 0.0f, 70.0f, 3.0f, 80.0f, 40.0f, 35.0f, 0.0f, 30.0f, 150.0f, 10000.0f},
     {40.0f, 0.0f, 20.0f, 2.0f, 10.0f, 10.0f, 30.0f, 0.0f, 20.0f, 0.0f, 0.0f}, 30.0f, {0xff2e3442, 0xff0a0c12, 0xffc8d4ff, 0xff0c1024}}, // 嵐: A dark, rushing swell
    {"Haruichiban", "First strong wind of spring", 1, 0, {15.0f, 0.0f, 60.0f, 2.4f, 70.0f, 25.0f, 45.0f, 10.0f, 0.0f, 150.0f, 12000.0f},
     {10.0f, 0.0f, 20.0f, 1.5f, 10.0f, -10.0f, 30.0f, 15.0f, 0.0f, 0.0f, 3000.0f}, 0.0f, {0xff3a5a3a, 0xff0e160e, 0xffc8f5a0, 0xff142408}}, // 春一番: A bright gust that opens up
    {"Kogarashi", "Cold winter wind", 0, 0, {240.0f, 35.0f, 40.0f, 1.4f, 40.0f, 60.0f, 25.0f, 0.0f, 0.0f, 300.0f, 8000.0f},
     {120.0f, 25.0f, 25.0f, 2.0f, 20.0f, 10.0f, 30.0f, 0.0f, 0.0f, 0.0f, -2000.0f}, 0.0f, {0xff2c3a4a, 0xff0a1017, 0xffa9c4dc, 0xff0c1622}}, // 木枯らし: Dry repeats blown away
    {"Konayuki", "Powder snow", 0, 0, {20.0f, 0.0f, 50.0f, 3.0f, 40.0f, 15.0f, 20.0f, 30.0f, 0.0f, 200.0f, 14000.0f},
     {10.0f, 0.0f, 20.0f, 2.0f, 20.0f, -10.0f, 25.0f, 20.0f, 0.0f, 0.0f, 3000.0f}, 0.0f, {0xff3a5a78, 0xff0c1824, 0xffe0f4ff, 0xff0c1a26}}, // 粉雪: Sparse glitter
    {"Yukigeshiki", "Snowy landscape", 1, 0, {30.0f, 0.0f, 70.0f, 4.0f, 90.0f, 55.0f, 20.0f, 0.0f, 0.0f, 150.0f, 8000.0f},
     {20.0f, 0.0f, 15.0f, 3.0f, 5.0f, 20.0f, 20.0f, 0.0f, 0.0f, 0.0f, -2000.0f}, 0.0f, {0xff3d5064, 0xff0f1620, 0xffeef6ff, 0xff0f1a26}}, // 雪景色: Soft, bright and wide; sound muffled by snow
    {"Fubuki", "Blizzard", 2, 0, {20.0f, 0.0f, 85.0f, 7.0f, 90.0f, 35.0f, 50.0f, 45.0f, 0.0f, 200.0f, 12000.0f},
     {10.0f, 0.0f, 15.0f, 4.0f, 10.0f, -10.0f, 30.0f, 25.0f, 0.0f, 0.0f, 2000.0f}, 30.0f, {0xff2f5266, 0xff0a1620, 0xffaef0ff, 0xff05202a}}, // 吹雪: Dense, swirling shimmer
    {"Juhyou", "Frost-covered trees", 0, 0, {10.0f, 0.0f, 55.0f, 2.5f, 70.0f, 20.0f, 5.0f, 0.0f, 0.0f, 180.0f, 13000.0f},
     {10.0f, 0.0f, 30.0f, 3.0f, 20.0f, -5.0f, 5.0f, 10.0f, 0.0f, 0.0f, 2000.0f}, 0.0f, {0xff2a4a5a, 0xff08161c, 0xffc8f8ff, 0xff05202a}}, // 樹氷: Frozen and still; made for Freeze
    {"Tsurara", "Icicles", 0, 0, {90.0f, 35.0f, 40.0f, 1.6f, 40.0f, 15.0f, 10.0f, 20.0f, 0.0f, 250.0f, 14000.0f},
     {60.0f, 20.0f, 20.0f, 1.5f, 20.0f, -5.0f, 10.0f, 15.0f, 0.0f, 0.0f, 2000.0f}, 0.0f, {0xff2a4c5e, 0xff08141c, 0xffd0f6ff, 0xff05202a}}, // つらら: Bright, dripping repeats
    {"Hoshizora", "Starry sky", 2, 0, {60.0f, 0.0f, 90.0f, 8.0f, 95.0f, 40.0f, 55.0f, 20.0f, 0.0f, 120.0f, 12000.0f},
     {60.0f, 0.0f, 10.0f, 6.0f, 5.0f, 10.0f, 35.0f, 20.0f, 0.0f, 0.0f, 2000.0f}, 30.0f, {0xff1d2b4d, 0xff0a0f1e, 0xff86c8ff, 0xff07101f}}, // 星空: Vast and slow, with faint sparkles
    {"Tsukiakari", "Moonlight", 2, 0, {40.0f, 0.0f, 70.0f, 4.8f, 85.0f, 50.0f, 45.0f, 0.0f, 15.0f, 180.0f, 7000.0f},
     {30.0f, 0.0f, 20.0f, 3.0f, 10.0f, 25.0f, 25.0f, 0.0f, 15.0f, 0.0f, -3000.0f}, 0.0f, {0xff3c3550, 0xff0d0b16, 0xffe8d9a8, 0xff1c1708}}, // 月明かり: Dark, blurred and dreamy
    {"Amanogawa", "The Milky Way", 1, 0, {40.0f, 0.0f, 90.0f, 14.0f, 95.0f, 30.0f, 40.0f, 60.0f, 0.0f, 150.0f, 13000.0f},
     {30.0f, 0.0f, 10.0f, 5.0f, 5.0f, -10.0f, 30.0f, 30.0f, 0.0f, 0.0f, 2000.0f}, 0.0f, {0xff24204a, 0xff090818, 0xffc0b8ff, 0xff140f30}}, // 天の川: An endless rising shimmer
    {"Nagareboshi", "Shooting star", 1, 0, {320.0f, 55.0f, 55.0f, 2.0f, 60.0f, 30.0f, 20.0f, 10.0f, 0.0f, 200.0f, 12000.0f},
     {150.0f, 25.0f, 20.0f, 2.0f, 20.0f, 10.0f, 20.0f, 15.0f, 0.0f, 0.0f, -2000.0f}, 0.0f, {0xff1a2040, 0xff070a18, 0xffffe9a8, 0xff2a1e04}}, // 流れ星: One long trail of echoes across a wide sky
}};

/** 最初に挿したときの天気 (Issue #48) */
inline constexpr std::string_view initialWeatherName = "Hoshizora";

inline int findWeather (std::string_view name) noexcept
{
    for (size_t i = 0; i < weathers.size(); ++i)
        if (name == weathers[i].name)
            return static_cast<int> (i);
    return -1;
}

/** X を上乗せした、実際に効く値。weather が -1 (天気が無い) なら上乗せしない */
inline float effectiveKnob (int knob, float base, float xPercent, int weather) noexcept
{
    if (weather < 0 || weather >= static_cast<int> (weathers.size()))
        return param::clampKnob (knob, base);
    const float delta = weathers[static_cast<size_t> (weather)].xDelta[static_cast<size_t> (knob)];
    return param::clampKnob (knob, base + delta * xPercent * 0.01f);
}

} // namespace sora
