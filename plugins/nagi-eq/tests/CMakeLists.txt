add_executable(nagi_eq_tests solo_test.cpp)
target_include_directories(nagi_eq_tests PRIVATE ../src/core)
target_link_libraries(nagi_eq_tests PRIVATE skp::dsp Catch2::Catch2WithMain)

# 実行ファイルをまるごと 1 つのテストとして登録する (理由は libs/skp_dsp/tests/CMakeLists.txt)
add_test(NAME nagi_eq_tests COMMAND nagi_eq_tests)
