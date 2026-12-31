# 新しいプラグインのひな形 (ゲインだけのエフェクト)。scripts/new-plugin.sh がこのフォルダを複製する。
# ひな形自身も毎回ビルドして、共有ライブラリとの配線が壊れていないことを確かめる
skp_add_plugin(SkTemplate
	PRODUCT_NAME "Sk Template"
	PLUGIN_CODE Tmpl
	IS_SYNTH FALSE
	NEEDS_MIDI_INPUT FALSE
	NEEDS_MIDI_OUTPUT FALSE
	SOURCES
		src/PluginProcessor.cpp
		src/PluginEditor.cpp)
