# 外部の依存を取ってくる。版はここで固定する
include(FetchContent)

set(SKP_JUCE_VERSION "9.0.7")
set(SKP_CATCH2_VERSION "v3.16.1")

# 依存の置き場。worktree ごとに JUCE を clone し直さないよう、既定ではメインの checkout の .deps/ を共有する
# (git の外で使うときは、このソースツリーの .deps/)。SKP_DEPS_DIR で変えられる
if(NOT SKP_DEPS_DIR)
	set(SKP_DEPS_DIR "${CMAKE_SOURCE_DIR}/.deps")
	find_package(Git QUIET)
	if(Git_FOUND)
		execute_process(
			COMMAND "${GIT_EXECUTABLE}" rev-parse --path-format=absolute --git-common-dir
			WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
			OUTPUT_VARIABLE skp_git_common_dir
			OUTPUT_STRIP_TRAILING_WHITESPACE
			ERROR_QUIET
			RESULT_VARIABLE skp_git_result)
		if(skp_git_result EQUAL 0 AND skp_git_common_dir MATCHES "/\\.git$")
			get_filename_component(skp_main_checkout "${skp_git_common_dir}" DIRECTORY)
			set(SKP_DEPS_DIR "${skp_main_checkout}/.deps")
		endif()
	endif()
endif()
set(SKP_DEPS_DIR "${SKP_DEPS_DIR}" CACHE PATH "外部の依存 (JUCE など) の置き場")
set(FETCHCONTENT_BASE_DIR "${SKP_DEPS_DIR}")
message(STATUS "skplugins: 依存の置き場 = ${SKP_DEPS_DIR}")

FetchContent_Declare(JUCE
	GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
	GIT_TAG "${SKP_JUCE_VERSION}"
	GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

if(SKP_BUILD_TESTS)
	FetchContent_Declare(Catch2
		GIT_REPOSITORY https://github.com/catchorg/Catch2.git
		GIT_TAG "${SKP_CATCH2_VERSION}"
		GIT_SHALLOW TRUE)
	FetchContent_MakeAvailable(Catch2)
	list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")
endif()
