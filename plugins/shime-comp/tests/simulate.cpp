// 合わせ込み用のシミュレーター (Issue #36)。プラグインと同じ処理 (src/core) に、標準入力の音を通して標準出力に書く。
// 音は 32 bit 浮動小数点の 2 チャンネルのインターリーブ。
//
//   shime_comp_simulate voice <mode 0-3> <閾値 dBFS> [名前=値 ...]   1 つのモードの圧縮と音色だけ (閾値を直接決める)
//   shime_comp_simulate chain <mode 0-3> <Reduction> <link 0/1> <transformer 0/1> <output dB>
//
// 名前=値 は VoiceParams の項目 (dbDomain, feedback, ripple, delay, attack, slowAttack, fastRelease, slowReleaseMin, slowReleaseMax, slowShare, memoryCharge,
// memoryDischarge, memoryFull, releaseSlope, attackSlope, scFreq, scGain, scQ, h2, shelfFreq, shelfGain)。サンプルレートは環境変数 SHIME_FS (既定 48000)

#include "Compressor.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace shime::dsp;

namespace
{
bool setField (VoiceParams& p, const std::string& key, float v)
{
    struct Field
    {
        const char* name;
        float VoiceParams::* member;
    };
    static const Field fields[] = {
        {"dbDomain", &VoiceParams::dbDomain},
        {"feedback", &VoiceParams::feedback},
        {"ripple", &VoiceParams::rippleSeconds},
        {"delay", &VoiceParams::delaySeconds},
        {"attack", &VoiceParams::attackSeconds},
        {"slowAttack", &VoiceParams::slowAttackSeconds},
        {"fastRelease", &VoiceParams::fastReleaseSeconds},
        {"slowReleaseMin", &VoiceParams::slowReleaseMinSeconds},
        {"slowReleaseMax", &VoiceParams::slowReleaseMaxSeconds},
        {"slowShare", &VoiceParams::slowShare},
        {"memoryCharge", &VoiceParams::memoryChargeSeconds},
        {"memoryDischarge", &VoiceParams::memoryDischargeSeconds},
        {"memoryFull", &VoiceParams::memoryFullDb},
        {"scFreq", &VoiceParams::sidechainFreq},
        {"scGain", &VoiceParams::sidechainGainDb},
        {"scQ", &VoiceParams::sidechainQ},
        {"releaseSlope", &VoiceParams::releaseSlope},
        {"attackSlope", &VoiceParams::attackSlope},
        {"h2", &VoiceParams::h2},
        {"shelfFreq", &VoiceParams::shelfFreq},
        {"shelfGain", &VoiceParams::shelfGainDb},
    };
    for (const auto& f : fields)
        if (key == f.name)
        {
            p.*(f.member) = v;
            return true;
        }
    return false;
}

std::vector<float> readAll()
{
    std::vector<float> data;
    float buf[8192];
    size_t got;
    while ((got = std::fread (buf, sizeof (float), 8192, stdin)) > 0)
        data.insert (data.end(), buf, buf + got);
    return data;
}
} // namespace

int main (int argc, char** argv)
{
    if (argc < 4)
    {
        std::fprintf (stderr, "usage: see the comment at the top of simulate.cpp\n");
        return 1;
    }
    const double fs = std::getenv ("SHIME_FS") ? std::atof (std::getenv ("SHIME_FS")) : 48000.0;
    const std::string kind = argv[1];
    const auto mode = static_cast<Mode> (std::atoi (argv[2]));

    auto data = readAll();
    const int n = static_cast<int> (data.size() / 2);
    std::vector<float> l (static_cast<size_t> (n)), r (static_cast<size_t> (n));
    for (int i = 0; i < n; ++i)
    {
        l[static_cast<size_t> (i)] = data[static_cast<size_t> (2 * i)];
        r[static_cast<size_t> (i)] = data[static_cast<size_t> (2 * i + 1)];
    }

    if (kind == "voice")
    {
        VoiceParams p = modeDefaults (mode);
        for (int a = 4; a < argc; ++a)
        {
            const std::string s = argv[a];
            const auto eq = s.find ('=');
            if (eq == std::string::npos || ! setField (p, s.substr (0, eq), static_cast<float> (std::atof (s.c_str() + eq + 1))))
            {
                std::fprintf (stderr, "unknown parameter: %s\n", s.c_str());
                return 1;
            }
        }
        Voice v;
        v.setCurve (curveFor (mode));
        v.setParams (p);
        v.setThreshold (static_cast<float> (std::atof (argv[3])));
        v.prepare (fs);
        for (int i = 0; i < n; ++i)
        {
            const float x[2] = {l[static_cast<size_t> (i)], r[static_cast<size_t> (i)]};
            const float g = v.detect (x, 2);
            l[static_cast<size_t> (i)] = v.colour (x[0] * g, 0);
            r[static_cast<size_t> (i)] = v.colour (x[1] * g, 1);
        }
    }
    else if (kind == "chain" && argc >= 7)
    {
        Compressor c;
        c.setMode (mode);
        c.setReduction (static_cast<float> (std::atof (argv[3])));
        c.setMakeupDb (std::atoi (argv[4]) != 0 ? referenceReductionDb (mode, static_cast<float> (std::atof (argv[3]))) : 0.0f);
        c.setTransformer (std::atoi (argv[5]) != 0);
        c.setOutputDb (static_cast<float> (std::atof (argv[6])));
        c.prepare (fs);
        float* ch[2] = {l.data(), r.data()};
        constexpr int block = 512;
        for (int i = 0; i < n; i += block)
        {
            float* p[2] = {ch[0] + i, ch[1] + i};
            c.process (p, 2, std::min (block, n - i));
        }
    }
    else
    {
        std::fprintf (stderr, "unknown kind: %s\n", kind.c_str());
        return 1;
    }

    for (int i = 0; i < n; ++i)
    {
        data[static_cast<size_t> (2 * i)] = l[static_cast<size_t> (i)];
        data[static_cast<size_t> (2 * i + 1)] = r[static_cast<size_t> (i)];
    }
    std::fwrite (data.data(), sizeof (float), data.size(), stdout);
    return 0;
}
