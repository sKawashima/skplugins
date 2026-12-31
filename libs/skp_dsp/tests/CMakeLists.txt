add_executable(skp_dsp_tests decibels_test.cpp)
target_link_libraries(skp_dsp_tests PRIVATE skp::dsp Catch2::Catch2WithMain)

include(Catch)
catch_discover_tests(skp_dsp_tests)
