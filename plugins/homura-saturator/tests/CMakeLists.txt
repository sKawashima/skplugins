# 音質評価 (PR #37 で決めた基準)。プラグインのプロセッサーそのものに試験信号を通して測り、基準を満たすかを見る。
# プロセッサーは JUCE を使うので、プラグインの共有コード (HomuraSaturator) にリンクする。
# JUCE モジュールのヘッダーの場所と設定は共有コードには PRIVATE で付いているので、ここでそろえる
add_executable(homura_saturator_quality_tests quality_test.cpp)
target_include_directories(homura_saturator_quality_tests PRIVATE
	../src
	$<TARGET_PROPERTY:HomuraSaturator,INCLUDE_DIRECTORIES>)
target_compile_definitions(homura_saturator_quality_tests PRIVATE
	$<TARGET_PROPERTY:HomuraSaturator,COMPILE_DEFINITIONS>)
target_compile_features(homura_saturator_quality_tests PRIVATE cxx_std_20)
target_link_libraries(homura_saturator_quality_tests PRIVATE HomuraSaturator Catch2::Catch2WithMain)

# 実行ファイルをまるごと 1 つのテストとして登録する (理由は libs/skp_dsp/tests/CMakeLists.txt)
add_test(NAME homura_saturator_quality_tests COMMAND homura_saturator_quality_tests)
# 処理の速さは時間で決まるので、合否に入れずに倍率を出すだけ (CI のログで見る)。合否を見るときは手元で
# HOMURA_CHECK_SPEED=1 を付けて homura_saturator_quality_tests "[.speed]" を流す
add_test(NAME homura_saturator_speed COMMAND homura_saturator_quality_tests "[.speed]")
