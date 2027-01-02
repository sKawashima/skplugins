# SORA Reverb: 天気 (38 種のプリセット) を選んで使うリバーブ。性格 (Close / Wide / Drift) × 形 (Natural / Reverse / Gated) に、
# Echo (Predelay のくり返し)・Shimmer (1 オクターブ上)・Deep (1 オクターブ下) を重ねる (Issue #48)
skp_add_plugin(SoraReverb
	PRODUCT_NAME "SORA Reverb"
	PLUGIN_CODE Sorv
	IS_SYNTH FALSE
	NEEDS_MIDI_INPUT FALSE
	NEEDS_MIDI_OUTPUT FALSE
	SOURCES
		src/PluginProcessor.cpp
		src/PluginEditor.cpp
		src/Views.cpp)

# 単体テスト。プロセッサーに試験信号を通して、壊れない (発散しない・NaN を出さない) ことと、決めた振る舞いを確かめる
if(SKP_BUILD_TESTS)
	add_subdirectory(tests)
endif()
