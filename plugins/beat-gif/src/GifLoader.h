#pragma once

#include "core/GifDecoder.h"

#include <juce_events/juce_events.h>
#include <juce_core/juce_core.h>

#include <functional>

// GIF ファイルの読み込みと展開を、メッセージスレッドを止めないよう別スレッドで行う。
// 結果は onLoaded でメッセージスレッドに渡す。読み込み中に次を頼んだら、古い方の結果は捨てる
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
        beatgif::GifAnimation animation;
    };

    GifLoader();
    ~GifLoader() override;

    void load (const juce::String& path);

    std::function<void (Result&&)> onLoaded;

private:
    void run() override;
    void handleAsyncUpdate() override;

    juce::CriticalSection lock;
    juce::String pendingPath;
    bool hasPending = false;
    int requestId = 0;
    std::optional<Result> finished;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GifLoader)
};
