cmake_minimum_required(VERSION 3.20)
project(opcode-compiler LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_SKIP_RPATH TRUE)
set(CMAKE_VERBOSE_MAKEFILE OFF)

list(PREPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake/Modules")

option(CSOUND_JIT_WERROR "Treat compiler warnings as errors" OFF)
option(CSOUND_JIT_VERBOSE "Print JIT compiler driver diagnostics at runtime" OFF)
option(USE_DOUBLE "Use 64-bit floats for audio samples" ON)
set(APIVERSION "7.0" CACHE STRING "Csound API version for the plugin install directory")

if(APPLE)
  list(APPEND CMAKE_PREFIX_PATH /opt/homebrew)
endif()

if(APPLE AND NOT zstd_DIR)
  file(GLOB _zstd_cmake_dirs
    "/opt/homebrew/Cellar/zstd/*/lib/cmake/zstd"
    "/usr/local/Cellar/zstd/*/lib/cmake/zstd")
  if(_zstd_cmake_dirs)
    list(SORT _zstd_cmake_dirs COMPARE STRING ORDER DESCENDING)
    list(GET _zstd_cmake_dirs 0 _zstd_dir)
    set(zstd_DIR "${_zstd_dir}")
  endif()
endif()

find_package(CSOUND REQUIRED)
find_package(zstd CONFIG QUIET)
find_package(LLVM 15 CONFIG REQUIRED)
if(LLVM_PACKAGE_VERSION VERSION_LESS 15.0 OR LLVM_PACKAGE_VERSION VERSION_GREATER_EQUAL 19.0)
  message(FATAL_ERROR "LLVM/Clang >= 15.0 and < 19.0 is required (found ${LLVM_PACKAGE_VERSION})")
endif()
find_package(Clang CONFIG REQUIRED)

message(STATUS "LLVM ${LLVM_PACKAGE_VERSION}: ${LLVM_DIR}")
message(STATUS "Clang: ${Clang_DIR}")
message(STATUS "Csound headers: ${CSOUND_INCLUDE_DIRS}")
if(APPLE)
  message(STATUS "Csound framework: ${CSOUND_LIBRARY}")
else()
  message(STATUS "Csound library: ${CSOUND_LIBRARY}")
endif()

set(CSOUND_JIT_RESOURCE_DIR
  "${LLVM_LIBRARY_DIR}/clang/${LLVM_VERSION_MAJOR}.${LLVM_VERSION_MINOR}.${LLVM_VERSION_PATCH}")
if(NOT EXISTS "${CSOUND_JIT_RESOURCE_DIR}/include/stddef.h")
  set(CSOUND_JIT_RESOURCE_DIR "")
  message(WARNING
    "Clang resource dir not found under ${LLVM_LIBRARY_DIR}/clang; builtin includes will be inferred at runtime")
endif()

set(CSOUND_JIT_OSX_SYSROOT "")
if(APPLE)
  if(CMAKE_OSX_SYSROOT)
    set(CSOUND_JIT_OSX_SYSROOT "${CMAKE_OSX_SYSROOT}")
  else()
    execute_process(COMMAND xcrun --show-sdk-path
      OUTPUT_VARIABLE _csound_jit_sdk
      OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    set(CSOUND_JIT_OSX_SYSROOT "${_csound_jit_sdk}")
  endif()
  message(STATUS "JIT SDK sysroot: ${CSOUND_JIT_OSX_SYSROOT}")
endif()

set(CSOUND_JIT_STD_FLAG "-std=c++17")

set(_jit_includes ${CSOUND_INCLUDE_DIRS} "${CMAKE_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/examples")
if(APPLE)
  list(APPEND _jit_includes
    "/Library/Frameworks/CsoundLib64.framework/Headers"
    "$ENV{HOME}/Library/Frameworks/CsoundLib64.framework/Headers")
endif()
list(REMOVE_DUPLICATES _jit_includes)
set(CSOUND_JIT_INCLUDE_DIRS_LIST "")
foreach(_dir IN LISTS _jit_includes)
  string(APPEND CSOUND_JIT_INCLUDE_DIRS_LIST "  \"${_dir}\",\n")
endforeach()
configure_file(cmake/jit_config.h.in "${CMAKE_CURRENT_BINARY_DIR}/jit_config.h" @ONLY)

if(USE_DOUBLE)
  set(_plugin_suffix "plugins64")
else()
  set(_plugin_suffix "plugins")
endif()
if(APPLE)
  set(_default_plugin_dir "$ENV{HOME}/Library/csound/${APIVERSION}/${_plugin_suffix}")
elseif(UNIX)
  set(_default_plugin_dir "$ENV{HOME}/.local/lib/csound/${APIVERSION}/${_plugin_suffix}")
else()
  set(_default_plugin_dir "$ENV{LOCALAPPDATA}/csound/${APIVERSION}/${_plugin_suffix}")
endif()
set(PLUGIN_INSTALL_DIR "${_default_plugin_dir}" CACHE PATH "Csound user plugin install directory")
message(STATUS "Plugins will be installed at: ${PLUGIN_INSTALL_DIR}")

add_library(module_compiler SHARED module_compiler.cpp udo_compiler.cpp)
target_include_directories(module_compiler PRIVATE
  "${CMAKE_CURRENT_BINARY_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}"
  ${CSOUND_INCLUDE_DIRS}
  ${LLVM_INCLUDE_DIRS}
  ${Clang_INCLUDE_DIRS})

separate_arguments(_llvm_defs NATIVE_COMMAND "${LLVM_DEFINITIONS}")
separate_arguments(_clang_defs NATIVE_COMMAND "${Clang_DEFINITIONS}")
target_compile_definitions(module_compiler PRIVATE ${_llvm_defs} ${_clang_defs})
if(CSOUND_JIT_VERBOSE)
  target_compile_definitions(module_compiler PRIVATE CSOUND_JIT_VERBOSE)
endif()
if(APPLE AND LLVM_VERSION_MAJOR LESS 16)
  target_compile_definitions(module_compiler PRIVATE CSOUND_JIT_APPLE_CLANG15_WORKAROUND)
endif()

if(NOT MSVC)
  target_compile_options(module_compiler PRIVATE -fno-rtti -Wall -Wno-missing-field-initializers)
  if(CSOUND_JIT_WERROR)
    target_compile_options(module_compiler PRIVATE -Werror)
  endif()
endif()

set(_clang_targets
  clangTooling clangFrontendTool clangFrontend clangDriver clangSerialization
  clangCodeGen clangParse clangSema clangStaticAnalyzerFrontend
  clangStaticAnalyzerCheckers clangStaticAnalyzerCore clangAnalysis
  clangARCMigrate clangRewrite clangRewriteFrontend clangEdit clangAST
  clangASTMatchers clangLex clangBasic clangSupport)
set(_clang_libs)
foreach(_target IN LISTS _clang_targets)
  if(TARGET ${_target})
    list(APPEND _clang_libs ${_target})
  endif()
endforeach()
if(NOT _clang_libs AND TARGET clang-cpp)
  list(APPEND _clang_libs clang-cpp)
endif()
if(NOT _clang_libs)
  message(FATAL_ERROR "No usable Clang CMake targets were found in ${Clang_DIR}")
endif()

llvm_map_components_to_libnames(_llvm_libs
  native orcjit mcjit executionengine target option support)
target_link_libraries(module_compiler PRIVATE ${_clang_libs} ${_llvm_libs})
if(UNIX AND NOT APPLE AND CSOUND_LIBRARIES)
  target_link_libraries(module_compiler PRIVATE ${CSOUND_LIBRARIES})
endif()

install(TARGETS module_compiler
  LIBRARY DESTINATION "${PLUGIN_INSTALL_DIR}"
  ARCHIVE DESTINATION "${PLUGIN_INSTALL_DIR}")
