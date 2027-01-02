cmake_minimum_required(VERSION 3.22)

# project() より前に決める必要があるもの
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "macOS の最低対応バージョン")
# Windows はランタイムを静的リンクする (ユーザーの環境に VC++ 再頒布パッケージを要求しない)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# 版番号は全プラグイン共通。version.txt の major.minor に patch を付ける。
# リリースのビルドでは CI が -DSKP_VERSION=<major.minor.実行番号> を渡す (.github/workflows/release.yml)
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/version.txt" skp_major_minor LIMIT_COUNT 1)
if(NOT skp_major_minor MATCHES "^[0-9]+\\.[0-9]+$")
	message(FATAL_ERROR "version.txt は major.minor の形にする: '${skp_major_minor}'")
endif()
# -DSKP_VERSION で渡されたときだけ、その値を使う。既定の値はキャッシュに入れない
# (入れると、version.txt を変えても、前に configure したときの値が残る)
if(NOT DEFINED CACHE{SKP_VERSION})
	set(SKP_VERSION "${skp_major_minor}.0")
endif()
if(NOT SKP_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
	message(FATAL_ERROR "SKP_VERSION は major.minor.patch の形にする: '${SKP_VERSION}'")
endif()

project(skplugins VERSION ${SKP_VERSION} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ソースは UTF-8 で書く。MSVC は既定ではシステムの文字コードで読むので、日本語の文字列が化けないよう明示する
if(MSVC)
	add_compile_options(/utf-8)
endif()

option(SKP_BUILD_TESTS "共有ライブラリの単体テストをビルドする" ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(Dependencies)
include(SkPlugin)

if(SKP_BUILD_TESTS)
	enable_testing()
endif()

# 使い回す要素
add_subdirectory(libs/skp_dsp)
juce_add_module(libs/skp_ui ALIAS_NAMESPACE skp)
juce_add_module(libs/skp_core ALIAS_NAMESPACE skp)

# plugins/ 直下の、CMakeLists.txt を持つフォルダをすべてプラグインとして足す (登録の手間を無くす)。
# SKP_PLUGINS にフォルダ名を ; 区切りで渡すと、そのプラグインだけを足す。CI が、差分のあるプラグインだけを
# ビルド・テストするのに使う (scripts/changed-plugins.sh)。空なら全部
set(SKP_PLUGINS "" CACHE STRING "ビルドするプラグインのフォルダ名 (; 区切り)。空なら全部")
file(GLOB plugin_lists CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/plugins/*/CMakeLists.txt")
# 名前は、実際にあるプラグインのフォルダ名と照らす (パスの存在だけを見ると、.. なども通ってしまう)
set(all_plugin_names "")
foreach(plugin_list IN LISTS plugin_lists)
	get_filename_component(plugin_dir "${plugin_list}" DIRECTORY)
	get_filename_component(plugin_name "${plugin_dir}" NAME)
	list(APPEND all_plugin_names "${plugin_name}")
endforeach()
foreach(plugin_name IN LISTS SKP_PLUGINS)
	if(NOT plugin_name IN_LIST all_plugin_names)
		message(FATAL_ERROR "SKP_PLUGINS のプラグインがありません: '${plugin_name}'")
	endif()
endforeach()
foreach(plugin_list IN LISTS plugin_lists)
	get_filename_component(plugin_dir "${plugin_list}" DIRECTORY)
	get_filename_component(plugin_name "${plugin_dir}" NAME)
	# 空かどうかは文字列で比べる (真偽で見ると、off や no という名前のプラグインで全部を足してしまう)
	if(NOT "${SKP_PLUGINS}" STREQUAL "" AND NOT plugin_name IN_LIST SKP_PLUGINS)
		# ビルドしないプラグインも、PLUGIN_CODE とターゲット名の重なりは確かめる (cmake/SkPlugin.cmake)
		skp_claim_plugin_ids_from("${plugin_list}")
		continue()
	endif()
	add_subdirectory("${plugin_dir}")
endforeach()
