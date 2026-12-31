add_executable(beat_gif_tests
	gif_decoder_test.cpp
	beat_loop_test.cpp
	../src/core/GifDecoder.cpp)
target_include_directories(beat_gif_tests PRIVATE ../src/core)
target_compile_definitions(beat_gif_tests PRIVATE BEATGIF_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
target_compile_features(beat_gif_tests PRIVATE cxx_std_20)
target_link_libraries(beat_gif_tests PRIVATE Catch2::Catch2WithMain)

# 実行ファイルをまるごと 1 つのテストとして登録する (理由は libs/skp_dsp/tests/CMakeLists.txt)
add_test(NAME beat_gif_tests COMMAND beat_gif_tests)
