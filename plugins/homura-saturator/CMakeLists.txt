# HOMURA Saturator: 量 (Drive) と音色 (Character: アナログ回路 ↔ 真空管) の 2 ノブのサチュレーター (Issue #35)
skp_add_plugin(HomuraSaturator
	PRODUCT_NAME "HOMURA Saturator"
	PLUGIN_CODE Hmst
	IS_SYNTH FALSE
	NEEDS_MIDI_INPUT FALSE
	NEEDS_MIDI_OUTPUT FALSE
	SOURCES
		src/PluginProcessor.cpp
		src/PluginEditor.cpp
		src/Views.cpp)

# スペクトル (ピンクノイズが水平に見えるアナライザー) と、オーバーサンプリング (juce_dsp) は libs/skp_core から使う
target_link_libraries(HomuraSaturator PRIVATE skp::skp_core)

# 音質評価 (基準は PR #37)。プロセッサーに試験信号を通して測る
if(SKP_BUILD_TESTS)
	add_subdirectory(tests)
endif()
