add_executable(kowane_vox_clear_tests
	high_pass_test.cpp
	gate_test.cpp
	de_esser_test.cpp
	opto_comp_test.cpp)
target_include_directories(kowane_vox_clear_tests PRIVATE ../src/core)
target_compile_features(kowane_vox_clear_tests PRIVATE cxx_std_20)
target_link_libraries(kowane_vox_clear_tests PRIVATE Catch2::Catch2WithMain)

# 実行ファイルをまるごと 1 つのテストとして登録する (理由は libs/skp_dsp/tests/CMakeLists.txt)
add_test(NAME kowane_vox_clear_tests COMMAND kowane_vox_clear_tests)
