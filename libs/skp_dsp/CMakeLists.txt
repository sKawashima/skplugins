# JUCE に依存しない DSP。ヘッダーだけのライブラリで、Catch2 で単体テストする
add_library(skp_dsp INTERFACE)
add_library(skp::dsp ALIAS skp_dsp)
target_include_directories(skp_dsp INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(skp_dsp INTERFACE cxx_std_20)

if(SKP_BUILD_TESTS)
	add_subdirectory(tests)
endif()
