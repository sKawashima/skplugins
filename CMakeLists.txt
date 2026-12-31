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
set(SKP_VERSION "${skp_major_minor}.0" CACHE STRING "全プラグイン共通の版番号 (major.minor.patch)")
if(NOT SKP_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
	message(FATAL_ERROR "SKP_VERSION は major.minor.patch の形にする: '${SKP_VERSION}'")
endif()

project(skplugins VERSION ${SKP_VERSION} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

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

# plugins/ 直下の、CMakeLists.txt を持つフォルダをすべてプラグインとして足す (登録の手間を無くす)
file(GLOB plugin_lists CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/plugins/*/CMakeLists.txt")
foreach(plugin_list IN LISTS plugin_lists)
	get_filename_component(plugin_dir "${plugin_list}" DIRECTORY)
	add_subdirectory("${plugin_dir}")
endforeach()
