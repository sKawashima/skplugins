# SHIME Comp: 2A / 3A / 76 / 76 All をモードで切り替えるコンプ。操作は Reduction と Output (Issue #36)
skp_add_plugin(ShimeComp
	PRODUCT_NAME "SHIME Comp"
	PLUGIN_CODE Shcp
	IS_SYNTH FALSE
	NEEDS_MIDI_INPUT FALSE
	NEEDS_MIDI_OUTPUT FALSE
	SOURCES
		src/PluginProcessor.cpp
		src/PluginEditor.cpp
		src/Views.cpp)

target_include_directories(ShimeComp PRIVATE src/core)
# オーバーサンプリングに juce_dsp を使う
target_link_libraries(ShimeComp PRIVATE juce::juce_dsp)

# 音の処理 (src/core) は JUCE に依存しないので、JUCE 抜きで単体テストする
if(SKP_BUILD_TESTS)
	add_subdirectory(tests)
endif()
