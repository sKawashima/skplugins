# KOWANE Vox Clear: ボーカルの最初に挿す下処理 (ハイパス → ゲート → De-esser → 光学式コンプ。Issue #20)
skp_add_plugin(KowaneVoxClear
	PRODUCT_NAME "KOWANE Vox Clear"
	PLUGIN_CODE Kwvc
	IS_SYNTH FALSE
	NEEDS_MIDI_INPUT FALSE
	NEEDS_MIDI_OUTPUT FALSE
	SOURCES
		src/PluginProcessor.cpp
		src/PluginEditor.cpp
		src/Views.cpp)

target_include_directories(KowaneVoxClear PRIVATE src/core)
# スペクトルの FFT に juce_dsp を使う
target_link_libraries(KowaneVoxClear PRIVATE juce::juce_dsp)

# 音の処理 (src/core) は JUCE に依存しないので、JUCE 抜きで単体テストする
if(SKP_BUILD_TESTS)
	add_subdirectory(tests)
endif()
