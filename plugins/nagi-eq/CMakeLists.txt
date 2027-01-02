# NAGI EQ: ピンクノイズが水平線に見えるアナライザーの上で操作する EQ (Issue #4)
skp_add_plugin(NagiEq
	PRODUCT_NAME "NAGI EQ"
	PLUGIN_CODE Ngeq
	IS_SYNTH FALSE
	NEEDS_MIDI_INPUT FALSE
	NEEDS_MIDI_OUTPUT FALSE
	SOURCES
		src/PluginProcessor.cpp
		src/PluginEditor.cpp
		src/EqGraph.cpp)

# アナライザー (ピンクノイズが水平に見えるスペクトル) は libs/skp_core のものを使う
target_link_libraries(NagiEq PRIVATE skp::skp_core)
