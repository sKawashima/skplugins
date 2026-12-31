# プラグインの共通設定。plugins/<名前>/CMakeLists.txt から skp_add_plugin() を呼ぶ
#
#   skp_add_plugin(<ターゲット名>
#       PRODUCT_NAME "<表示名>"
#       PLUGIN_CODE <4 文字。大文字はちょうど 1 つ。プラグインごとに一意>
#       [juce_add_plugin に渡すほかの引数 (IS_SYNTH TRUE など)]
#       SOURCES <ソース...>)
#
# SOURCES は最後に書く (SOURCES より後ろの引数は、すべてソースとして扱われる)
#
# 会社名・メーカーコード・Bundle ID・出力フォーマット・版番号は、ここで全プラグイン共通に決める

set(SKP_COMPANY_NAME "sKryu Studio" CACHE STRING "プラグインの会社名")
set(SKP_MANUFACTURER_CODE "Skry" CACHE STRING "メーカーコード (4 文字。先頭だけ大文字)")
set(SKP_BUNDLE_ID_PREFIX "com.skryustudio" CACHE STRING "Bundle ID の接頭辞")
option(SKP_COPY_PLUGIN_AFTER_BUILD "ビルド後に、プラグインを OS のプラグインフォルダへコピーする" OFF)

# VST2 は出さない (ビルドに Steinberg の VST2 SDK が要る。docs/plugin-formats.md)
set(SKP_PLUGIN_FORMATS VST3 AU Standalone)
message(STATUS "skplugins: 出力フォーマット = ${SKP_PLUGIN_FORMATS} (AU は macOS のみ)")

function(skp_add_plugin target)
	cmake_parse_arguments(PARSE_ARGV 1 ARG "" "" "SOURCES")
	if(NOT ARG_SOURCES)
		message(FATAL_ERROR "skp_add_plugin(${target}): SOURCES が無い")
	endif()
	foreach(source IN LISTS ARG_SOURCES)
		if(source MATCHES "^[A-Z0-9_]+$")
			message(FATAL_ERROR "skp_add_plugin(${target}): SOURCES のあとに ${source} がある。SOURCES は最後に書く")
		endif()
	endforeach()
	foreach(fixed COMPANY_NAME PLUGIN_MANUFACTURER_CODE BUNDLE_ID FORMATS COPY_PLUGIN_AFTER_BUILD VERSION)
		if("${fixed}" IN_LIST ARG_UNPARSED_ARGUMENTS)
			message(FATAL_ERROR "skp_add_plugin(${target}): ${fixed} は cmake/SkPlugin.cmake が全プラグイン共通で決める")
		endif()
	endforeach()

	string(TOLOWER "${target}" target_lower)
	juce_add_plugin(${target}
		COMPANY_NAME "${SKP_COMPANY_NAME}"
		PLUGIN_MANUFACTURER_CODE "${SKP_MANUFACTURER_CODE}"
		BUNDLE_ID "${SKP_BUNDLE_ID_PREFIX}.${target_lower}"
		FORMATS ${SKP_PLUGIN_FORMATS}
		VERSION "${SKP_VERSION}"
		COPY_PLUGIN_AFTER_BUILD ${SKP_COPY_PLUGIN_AFTER_BUILD}
		# Standalone 版がオーディオ入力を開くときに、macOS が求める使用目的の記載 (NSMicrophoneUsageDescription)。
		# 無いと、入力を開いた時点で macOS がアプリを終了させる
		MICROPHONE_PERMISSION_ENABLED TRUE
		MICROPHONE_PERMISSION_TEXT "オーディオ入力を使うため、マイクへのアクセスが必要です。"
		${ARG_UNPARSED_ARGUMENTS})

	target_sources(${target} PRIVATE ${ARG_SOURCES})

	target_compile_definitions(${target} PUBLIC
		JUCE_WEB_BROWSER=0
		JUCE_USE_CURL=0
		# 1 にすると VST3 の ID が VST2 互換の形に変わる。リリース後に切り替えると、
		# 保存済みのセッションがプラグインを見つけられなくなる (docs/plugin-formats.md)
		JUCE_VST3_CAN_REPLACE_VST2=0)

	target_link_libraries(${target}
		PRIVATE
			skp::dsp
			skp::skp_ui
			juce::juce_audio_utils
		PUBLIC
			juce::juce_recommended_config_flags
			juce::juce_recommended_lto_flags
			juce::juce_recommended_warning_flags)
endfunction()
