add_executable(shime_comp_tests
	gain_curve_test.cpp
	voice_test.cpp
	compressor_test.cpp
	transformer_test.cpp)
target_include_directories(shime_comp_tests PRIVATE ../src/core)
target_compile_features(shime_comp_tests PRIVATE cxx_std_20)
target_link_libraries(shime_comp_tests PRIVATE Catch2::Catch2WithMain skp::dsp)

# 実行ファイルをまるごと 1 つのテストとして登録する (理由は libs/skp_dsp/tests/CMakeLists.txt)
add_test(NAME shime_comp_tests COMMAND shime_comp_tests)

# CLA に合わせ込むときに使うシミュレーター (テストではない。使い方は simulate.cpp の先頭)
add_executable(shime_comp_simulate simulate.cpp)
target_include_directories(shime_comp_simulate PRIVATE ../src/core)
target_compile_features(shime_comp_simulate PRIVATE cxx_std_20)
target_link_libraries(shime_comp_simulate PRIVATE skp::dsp)

# TrimData.h を作り直すときに使う (テストではない。使い方は make_trim.cpp の先頭)
add_executable(shime_comp_make_trim make_trim.cpp)
target_include_directories(shime_comp_make_trim PRIVATE ../src/core)
target_compile_features(shime_comp_make_trim PRIVATE cxx_std_20)
target_link_libraries(shime_comp_make_trim PRIVATE skp::dsp)
