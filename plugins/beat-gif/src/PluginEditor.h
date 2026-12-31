#pragma once

#include "GifLoader.h"
#include "PluginProcessor.h"
#include "core/BeatLoop.h"

// 画像の表示部分だけの UI。GIF が無いうちは「Drop GIF」の初期画面を出し、入ったら全面に GIF だけを出す
class BeatGifEditor final : public juce::AudioProcessorEditor,
                            public juce::FileDragAndDropTarget,
                            private juce::ChangeListener
{
public:
    explicit BeatGifEditor (BeatGifProcessor&);
    ~BeatGifEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray& files, int, int) override;
    void fileDragExit (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int, int) override;

    // GIF が出ているときにクリックすると、透過部分の背景を次の種類にする (Issue #7)
    void mouseUp (const juce::MouseEvent&) override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void onVBlank();
    void loadPathFromProcessor (bool force = false);
    void handleLoaded (GifLoader::Result&& result);
    void paintEmptyState (juce::Graphics&);

    static juce::String firstGif (const juce::StringArray& files);

    BeatGifProcessor& gifProcessor;
    GifLoader loader;

    juce::String loadedPath;    // 最後に読み込みを頼んだパス
    juce::String statusMessage; // 初期画面の「Drop GIF」の下に添える文 (not found など)
    bool dragging = false;
    bool constructed = false;

    std::vector<juce::Image> frames;
    beatgif::FrameSchedule schedule;
    int currentFrame = 0;
    double backgroundPhase = 0.0; // 虹色の背景の 1 周のどこにいるか

    // 右下のリサイズのつまみ。マウスが乗っているときだけ出す (Issue #7)
    std::unique_ptr<juce::ResizableCornerComponent> corner;
    juce::VBlankAttachment vBlank{this, [this] { onVBlank(); }};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BeatGifEditor)
};
