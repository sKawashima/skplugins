add_executable(skp_dsp_tests decibels_test.cpp biquad_test.cpp band_power_test.cpp saturation_test.cpp dc_blocker_test.cpp loudness_match_test.cpp)
target_link_libraries(skp_dsp_tests PRIVATE skp::dsp Catch2::Catch2WithMain)

# テストの実行ファイルを、まるごと 1 つの CTest のテストとして登録する。
# catch_discover_tests でテストケースごとに登録すると、テスト名をコマンドラインで渡すことになり、
# Windows では日本語のテスト名が化けて「一致するテストが無い」と失敗する
add_test(NAME skp_dsp_tests COMMAND skp_dsp_tests)
