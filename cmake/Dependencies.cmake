# 外部の依存を取ってくる。版はここで固定する
set(SKP_JUCE_VERSION "9.0.7")
set(SKP_CATCH2_VERSION "v3.16.1")

find_package(Git REQUIRED)

# 依存のソースの置き場。worktree ごとに JUCE を clone し直さないよう、既定ではメインの checkout の .deps/ を共有する
# (git の外で使うときは、このソースツリーの .deps/)。SKP_DEPS_DIR で変えられる。
# 共有するのはソースだけ。依存のビルドは、ビルドフォルダごとに ${CMAKE_BINARY_DIR}/_deps に分ける
# (Debug と Release、ジェネレーターの違うビルドが、同じ生成物を書き換え合わないようにする)
if(NOT SKP_DEPS_DIR)
	set(SKP_DEPS_DIR "${CMAKE_SOURCE_DIR}/.deps")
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
set(SKP_DEPS_DIR "${SKP_DEPS_DIR}" CACHE PATH "外部の依存 (JUCE など) のソースの置き場")
message(STATUS "skplugins: 依存のソースの置き場 = ${SKP_DEPS_DIR}")

# <置き場>/<名前>-<版> に、その版のソースを 1 度だけ clone する。場所を <出力変数> に返す。
# フォルダの名前に版を入れるので、版を上げても、古い版を使っているほかの worktree のビルドを壊さない
function(skp_fetch_source out_var name repository tag)
	set(dir "${SKP_DEPS_DIR}/${name}-${tag}")
	set(marker "${dir}/.skp-complete")
	if(NOT EXISTS "${marker}")
		message(STATUS "skplugins: ${name} ${tag} を取ってくる")
		# 別の名前で clone してから置き換える (途中で止まった clone を、そろったソースとして使わない)
		string(RANDOM LENGTH 8 suffix)
		set(tmp "${dir}.tmp-${suffix}")
		file(MAKE_DIRECTORY "${SKP_DEPS_DIR}")
		execute_process(
			COMMAND "${GIT_EXECUTABLE}" -c advice.detachedHead=false clone --quiet --depth 1 --branch "${tag}" "${repository}" "${tmp}"
			RESULT_VARIABLE result)
		if(NOT result EQUAL 0)
			file(REMOVE_RECURSE "${tmp}")
			message(FATAL_ERROR "${name} ${tag} を clone できない: ${repository}")
		endif()
		file(TOUCH "${tmp}/.skp-complete")
		if(EXISTS "${marker}")
			# clone しているあいだに、ほかの configure が先に置いた
			file(REMOVE_RECURSE "${tmp}")
		else()
			file(REMOVE_RECURSE "${dir}")
			file(RENAME "${tmp}" "${dir}")
		endif()
	endif()
	set(${out_var} "${dir}" PARENT_SCOPE)
endfunction()

skp_fetch_source(skp_juce_dir juce https://github.com/juce-framework/JUCE.git "${SKP_JUCE_VERSION}")
add_subdirectory("${skp_juce_dir}" "${CMAKE_BINARY_DIR}/_deps/juce")

if(SKP_BUILD_TESTS)
	skp_fetch_source(skp_catch2_dir catch2 https://github.com/catchorg/Catch2.git "${SKP_CATCH2_VERSION}")
	add_subdirectory("${skp_catch2_dir}" "${CMAKE_BINARY_DIR}/_deps/catch2")
endif()
