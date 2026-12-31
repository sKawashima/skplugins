#include "PluginEditor.h"

#include "Parameters.h"
#include "Theme.h"

namespace
{
using namespace kowane;

// 配置 (設計の座標)
constexpr float panelTop = 84.0f, panelHeight = 340.0f, panelWidth = 196.0f, panelGap = 18.0f, firstPanelX = 24.0f;
constexpr float displayTop = 50.0f, displayHeight = 140.0f, inset = 18.0f;

float panelX (int i) { return firstPanelX + i * (panelWidth + panelGap); }

const char* const titles[] = {"HIGH PASS", "GATE", "DE-ESS", "OPTO COMP"};
} // namespace

KowaneVoxClearEditor::KowaneVoxClearEditor (KowaneVoxClearProcessor& p)
    : AudioProcessorEditor (p), owner (p),
      hpView (p.spectrumTap, SpectrumTap::hpBefore, SpectrumTap::hpAfter, 20.0f, 1000.0f, "20", "1k"),
      deessView (p.spectrumTap, SpectrumTap::deessBefore, SpectrumTap::deessAfter, 2000.0f, 16000.0f, "2k", "16k"),
      gateView (p.waveTap, WaveView::Source::gate), compView (p.waveTap, WaveView::Source::comp),
      inputMeter (p.inputMeter, "IN"), outputMeter (p.outputMeter, "OUT")
{
    auto* hpFreq = p.parameters.getRawParameterValue (param::hpFreq);
    hpView.markerHz = [hpFreq, &p]
    { return p.parameters.getRawParameterValue (param::hpOn)->load() > 0.5f ? hpFreq->load() : 0.0f; };
    deessView.bandHz = {4000.0f, 12000.0f};

    for (auto* v : std::initializer_list<juce::Component*>{&hpView, &deessView, &gateView, &compView, &inputMeter,
                                                            &outputMeter})
        addAndMakeVisible (v);

    auto attachKnob = [this] (Knob& k, const char* id)
    {
        k.setLookAndFeel (&knobLookAndFeel);
        addAndMakeVisible (k);
        sliderAttachments.push_back (std::make_unique<SliderAttachment> (owner.parameters, id, k));
        if (auto* param = owner.parameters.getParameter (id))
            k.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
    };
    attachKnob (hpFreqKnob, param::hpFreq);
    attachKnob (gateThresholdKnob, param::gateThreshold);
    attachKnob (deessAmountKnob, param::deessAmount);
    attachKnob (peakReductionKnob, param::compPeakReduction);
    attachKnob (outputGainKnob, param::outputGain);

    auto attachButton = [this] (juce::Button& b, const char* id)
    {
        addAndMakeVisible (b);
        buttonAttachments.push_back (std::make_unique<ButtonAttachment> (owner.parameters, id, b));
    };
    attachButton (hpToggle, param::hpOn);
    attachButton (gateToggle, param::gateOn);
    attachButton (deessToggle, param::deessOn);
    attachButton (compToggle, param::compOn);
    attachButton (autoGainToggle, param::compAutoGain);

    // 縦横比を保って拡縮する (Issue #20)。setResizeLimits は今の大きさを収め直し、
    // resized() で保存済みの大きさを上書きするので、先に読んでおく
    const auto saved = owner.getEditorSize();
    constexpr double aspect = theme::designWidth / theme::designHeight;
    setResizable (true, true);
    setResizeLimits (KowaneVoxClearProcessor::minEditorWidth,
                     juce::roundToInt (KowaneVoxClearProcessor::minEditorWidth / aspect),
                     KowaneVoxClearProcessor::maxEditorWidth,
                     juce::roundToInt (KowaneVoxClearProcessor::maxEditorWidth / aspect));
    getConstrainer()->setFixedAspectRatio (aspect);
    const int width = juce::jlimit (KowaneVoxClearProcessor::minEditorWidth, KowaneVoxClearProcessor::maxEditorWidth,
                                    saved.x);
    setSize (width, juce::roundToInt (width / aspect));
    constructed = true;

    startTimerHz (30);
}

KowaneVoxClearEditor::~KowaneVoxClearEditor()
{
    stopTimer();
    for (auto* k : {&hpFreqKnob, &gateThresholdKnob, &deessAmountKnob, &peakReductionKnob, &outputGainKnob})
        k->setLookAndFeel (nullptr);
}

juce::Rectangle<int> KowaneVoxClearEditor::scaled (float x, float y, float w, float h) const
{
    const float s = getWidth() / theme::designWidth;
    return juce::Rectangle<float> (x * s, y * s, w * s, h * s).toNearestInt();
}

void KowaneVoxClearEditor::timerCallback()
{
    const double fs = owner.currentSampleRate.load();
    hpView.update (fs);
    deessView.update (fs);
    gateView.update();
    compView.update();
    inputMeter.update();
    outputMeter.update();
}

void KowaneVoxClearEditor::paint (juce::Graphics& g)
{
    const float s = getWidth() / theme::designWidth;
    g.fillAll (theme::background);

    // ロゴ (印 + KOWANE + VOX CLEAR)
    {
        auto symbol = theme::symbolPath();
        const float sym = 46.0f * s / 256.0f;
        symbol.applyTransform (juce::AffineTransform::scale (sym).translated (26.0f * s, 22.0f * s));
        g.setColour (theme::ink);
        g.strokePath (symbol, juce::PathStrokeType (theme::symbolStroke * sym, juce::PathStrokeType::curved,
                                                    juce::PathStrokeType::rounded));

        auto kowane = theme::kowanePath();
        const float k = 16.0f * s / 100.0f;
        kowane.applyTransform (juce::AffineTransform::scale (k).translated (86.0f * s, 30.0f * s));
        g.strokePath (kowane, juce::PathStrokeType (1.4f * s, juce::PathStrokeType::mitered,
                                                    juce::PathStrokeType::square));

        auto vox = theme::voxClearPath();
        const float v = 7.0f * s / 100.0f;
        vox.applyTransform (juce::AffineTransform::scale (v).translated (87.0f * s, 55.0f * s));
        g.setColour (theme::dim);
        g.strokePath (vox, juce::PathStrokeType (1.1f * s, juce::PathStrokeType::mitered, juce::PathStrokeType::square));
    }

    // 凡例 (BEFORE = 朱, AFTER = 白)
    {
        g.setFont (theme::font (12.0f * s, 0.15f));
        const auto legend = [&] (float x, juce::Colour c, const char* text)
        {
            g.setColour (c);
            g.fillRoundedRectangle (juce::Rectangle<float> (x * s, 42.0f * s, 10.0f * s, 10.0f * s), 2.0f * s);
            g.setColour (theme::dim);
            g.drawText (text, juce::Rectangle<float> ((x + 16.0f) * s, 38.0f * s, 80.0f * s, 18.0f * s),
                        juce::Justification::centredLeft);
        };
        legend (794.0f, theme::accent, "BEFORE");
        legend (890.0f, theme::ink, "AFTER");
    }

    // パネル
    g.setFont (theme::font (13.0f * s, 0.2f));
    for (int i = 0; i < 4; ++i)
    {
        const float x = panelX (i);
        g.setColour (theme::panel);
        g.fillRoundedRectangle (scaled (x, panelTop, panelWidth, panelHeight).toFloat(), 12.0f * s);
        g.setColour (theme::ink);
        g.drawText (titles[i], scaled (x + inset, panelTop + 16.0f, 130.0f, 20.0f), juce::Justification::centredLeft);
        if (i < 3)
        {
            // 信号の流れの向き
            const float cx = (x + panelWidth + 6.0f) * s, cy = (panelTop + panelHeight * 0.5f) * s;
            juce::Path chevron;
            chevron.startNewSubPath (cx, cy - 6.0f * s);
            chevron.lineTo (cx + 6.0f * s, cy);
            chevron.lineTo (cx, cy + 6.0f * s);
            g.setColour (theme::dim.withAlpha (0.7f));
            g.strokePath (chevron, juce::PathStrokeType (1.5f * s, juce::PathStrokeType::curved,
                                                         juce::PathStrokeType::rounded));
        }
    }
    const float outX = panelX (4);
    const float outW = theme::designWidth - 24.0f - outX;
    g.setColour (theme::panel);
    g.fillRoundedRectangle (scaled (outX, panelTop, outW, panelHeight).toFloat(), 12.0f * s);
    g.setColour (theme::ink);
    g.drawText ("OUT", scaled (outX + 16.0f, panelTop + 16.0f, 60.0f, 20.0f), juce::Justification::centredLeft);
}

void KowaneVoxClearEditor::resized()
{
    // 作っている途中の大きさ (setResizeLimits が収め直した仮の大きさ) は保存しない
    if (constructed)
        owner.setEditorSize (getWidth(), getHeight());

    const float s = getWidth() / theme::designWidth;
    const float displayW = panelWidth - inset * 2;

    std::array<juce::Button*, 4> toggles{&hpToggle, &gateToggle, &deessToggle, &compToggle};
    std::array<juce::Component*, 4> displays{&hpView, &gateView, &deessView, &compView};
    for (int i = 0; i < 4; ++i)
    {
        const float x = panelX (i);
        toggles[static_cast<std::size_t> (i)]->setBounds (scaled (x + panelWidth - 54.0f, panelTop + 16.0f, 36.0f, 20.0f));
        displays[static_cast<std::size_t> (i)]->setBounds (scaled (x + inset, panelTop + displayTop, displayW, displayHeight));
    }

    // ノブ: 円の直径 64 (コンプは AUTO GAIN の場所を空けるため 56)。円の下にラベルと値
    auto placeKnob = [&] (Knob& k, int panel, float centreY, float diameter)
    {
        k.setKnobDiameter (diameter * s);
        k.setBounds (scaled (panelX (panel) + inset, centreY - diameter * 0.5f - 1.0f, displayW, diameter + 46.0f));
    };
    placeKnob (hpFreqKnob, 0, panelTop + 245.0f, 64.0f);
    placeKnob (gateThresholdKnob, 1, panelTop + 245.0f, 64.0f);
    placeKnob (deessAmountKnob, 2, panelTop + 245.0f, 64.0f);
    placeKnob (peakReductionKnob, 3, panelTop + 232.0f, 56.0f);
    autoGainToggle.setBounds (scaled (panelX (3) + inset, panelTop + panelHeight - 38.0f, displayW, 24.0f));

    const float outX = panelX (4);
    const float outW = theme::designWidth - 24.0f - outX;
    inputMeter.setBounds (scaled (outX + 10.0f, panelTop + displayTop, 32.0f, 190.0f));
    outputMeter.setBounds (scaled (outX + outW - 42.0f, panelTop + displayTop, 32.0f, 190.0f));
    outputGainKnob.setKnobDiameter (48.0f * s);
    outputGainKnob.setBounds (scaled (outX + 4.0f, panelTop + 248.0f, outW - 8.0f, 48.0f + 46.0f));
}
