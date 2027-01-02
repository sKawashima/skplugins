# プロセッサーは JUCE を使うので、プラグインの共有コード (SoraReverb) にリンクする。
# JUCE モジュールのヘッダーの場所と設定は共有コードには PRIVATE で付いているので、ここでそろえる
add_executable(sora_reverb_tests processor_test.cpp)
target_include_directories(sora_reverb_tests PRIVATE
	../src
	$<TARGET_PROPERTY:SoraReverb,INCLUDE_DIRECTORIES>)
target_compile_definitions(sora_reverb_tests PRIVATE
	$<TARGET_PROPERTY:SoraReverb,COMPILE_DEFINITIONS>)
target_compile_features(sora_reverb_tests PRIVATE cxx_std_20)
target_link_libraries(sora_reverb_tests PRIVATE SoraReverb Catch2::Catch2WithMain)

# 実行ファイルをまるごと 1 つのテストとして登録する (理由は libs/skp_dsp/tests/CMakeLists.txt)
add_test(NAME sora_reverb_tests COMMAND sora_reverb_tests)
