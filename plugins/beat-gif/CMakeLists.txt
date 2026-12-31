skp_add_plugin(BeatGif
	PRODUCT_NAME "Beat GIF"
	PLUGIN_CODE Bgif
	IS_SYNTH FALSE
	NEEDS_MIDI_INPUT FALSE
	NEEDS_MIDI_OUTPUT FALSE
	SOURCES
		src/PluginProcessor.cpp
		src/PluginEditor.cpp
		src/GifLoader.cpp
		src/RainbowBackground.cpp
		src/core/GifDecoder.cpp)

# GIF の展開と拍の計算 (src/core) は JUCE に依存しないので、JUCE 抜きで単体テストする
if(SKP_BUILD_TESTS)
	add_subdirectory(tests)
endif()
