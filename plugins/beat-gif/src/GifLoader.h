#pragma once

#include "core/GifDecoder.h"

#include <juce_graphics/juce_graphics.h>

#include <functional>

// GIF ファイルの読み込み・展開・Image への変換を、メッセージスレッドを止めないよう別スレッドで行う。
// 結果は onLoaded でメッセージスレッドに渡す。読み込み中に次を頼んだら、古い方は途中でやめて捨てる
class GifLoader final : private juce::Thread, private juce::AsyncUpdater
{
public:
    enum class Status
    {
        loaded,
        notFound,
        tooLarge,
        unreadable,
    };

    struct Result
    {
        juce::String path;
        Status status = Status::unreadable;
        // 画面全体に重ね終えたフレーム。別スレッドで作るので SoftwareImageType にしてある
        std::vector<juce::Image> frames;
        std::vector<int> delaysMs;
    };

    GifLoader();
    ~GifLoader() override;

    void load (const juce::String& path);

    std::function<void (Result&&)> onLoaded;

private:
    void run() override;
    Result loadFile (const juce::String& path, int id);
    bool isStale (int id);
    void handleAsyncUpdate() override;

    juce::CriticalSection lock;
    juce::String pendingPath;
    bool hasPending = false;
    int requestId = 0;
    std::optional<Result> finished;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GifLoader)
};
