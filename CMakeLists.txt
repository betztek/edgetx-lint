cmake_minimum_required(VERSION 3.20)

# edgetx-lint
#
# Builds ONE linter backend for ONE (radio, EdgeTX version) pair by reusing
# EdgeTX's own native ("simu") CMake build: the EdgeTX tree is added as a
# subdirectory in native mode and the backend links the very same object
# libraries (radiolib_native + simu_drivers) that EdgeTX's gtests-radio links.
# Nothing in the EdgeTX tree is patched.
#
# Usage:
#   cmake -S . -B build/tx16s-v2.12.5 -G Ninja -DLINT_RADIO=tx16s \
#         [-DEDGETX_SRC=/path/to/edgetx/checkout]
#   cmake --build build/tx16s-v2.12.5
#
# The frontend dispatcher (edgetx-lint) has no EdgeTX dependency and is built
# by every configuration.

set(EDGETX_SRC "${CMAKE_CURRENT_SOURCE_DIR}/third_party/edgetx" CACHE PATH
    "EdgeTX source tree (git checkout of a release tag, with submodules)")
set(LINT_RADIO "tx16s" CACHE STRING "Radio to build the backend for (tx16s|pocket)")
option(LINT_FRONTEND_ONLY "Only build the dispatcher, no EdgeTX backend" OFF)

if(NOT EXISTS "${EDGETX_SRC}/radio/src/storage/yaml/yaml_parser.cpp")
  message(FATAL_ERROR "EDGETX_SRC=${EDGETX_SRC} is not an EdgeTX checkout "
                      "(run: git submodule update --init --recursive)")
endif()

# EdgeTX version of the tree we build against, parsed from its CMakeLists.txt
file(STRINGS "${EDGETX_SRC}/CMakeLists.txt" _etx_ver_lines
     REGEX "^set\\(VERSION_(MAJOR|MINOR|REVISION) \"[0-9]+\"\\)")
foreach(_l ${_etx_ver_lines})
  string(REGEX MATCH "VERSION_(MAJOR|MINOR|REVISION) \"([0-9]+)\"" _m "${_l}")
  set(EDGETX_VERSION_${CMAKE_MATCH_1} ${CMAKE_MATCH_2})
endforeach()
set(EDGETX_TAG "v${EDGETX_VERSION_MAJOR}.${EDGETX_VERSION_MINOR}.${EDGETX_VERSION_REVISION}")

# The native toolchain file only sets C++17 and a couple of warning flags.
if(NOT CMAKE_TOOLCHAIN_FILE AND NOT LINT_FRONTEND_ONLY)
  set(CMAKE_TOOLCHAIN_FILE "${EDGETX_SRC}/cmake/toolchain/native.cmake")
endif()

project(edgetx-lint C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" LINT_VERSION LIMIT_COUNT 1)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")

# ---------------------------------------------------------------- frontend
add_executable(edgetx-lint src/frontend/main.cpp)
target_compile_definitions(edgetx-lint PRIVATE LINT_VERSION="${LINT_VERSION}")
set_target_properties(edgetx-lint PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
# Release binaries should run on any recent glibc system without matching C++ runtime
target_link_options(edgetx-lint PRIVATE -static-libstdc++ -static-libgcc)

if(LINT_FRONTEND_ONLY)
  return()
endif()

# ---------------------------------------------------------------- backend
if(LINT_RADIO STREQUAL "tx16s")
  set(PCB X10)
  set(PCBREV TX16S)
elseif(LINT_RADIO STREQUAL "pocket")
  set(PCB X7)
  set(PCBREV POCKET)
else()
  message(FATAL_ERROR "Unsupported LINT_RADIO '${LINT_RADIO}' (tx16s|pocket)")
endif()

set(PCB ${PCB} CACHE STRING "EdgeTX PCB" FORCE)
set(PCBREV ${PCBREV} CACHE STRING "EdgeTX PCBREV" FORCE)
set(EdgeTX_SUPERBUILD OFF CACHE BOOL "" FORCE)
set(NATIVE_BUILD ON CACHE BOOL "" FORCE)
set(DISABLE_COMPANION ON CACHE BOOL "" FORCE)
set(TESTS_ASAN OFF CACHE BOOL "" FORCE)

# WebAssembly: one UI language (docs/WASM.md "Size"). EdgeTX's native builds
# default to ALL_LANGUAGES=ON (language picked at run time), which compiles in
# every translation plus the Chinese, Japanese, Korean and Taiwanese fonts:
# about 2 MB of the TX16S .wasm. The backends print English only
# (TRANSLATIONS defaults to EN). This is EdgeTX's own build option, not a
# change to its tree; native backends keep EdgeTX's default.
if(EMSCRIPTEN)
  set(ALL_LANGUAGES OFF CACHE BOOL "" FORCE)
endif()

add_subdirectory("${EDGETX_SRC}" edgetx EXCLUDE_FROM_ALL)

# WebAssembly (experimental, docs/WASM.md): EdgeTX's sources lean on headers
# that glibc/libstdc++ include transitively and Emscripten's libc++ doesn't.
# Force-include them on the command line instead of touching EdgeTX.
if(EMSCRIPTEN)
  set(LINT_WASM_FORCE_INCLUDES
    "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include cstdlib>"
    "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include cmath>"
    "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include vector>"
    "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include algorithm>")
  target_compile_options(radiolib_native PRIVATE ${LINT_WASM_FORCE_INCLUDES})
  target_compile_options(simu_drivers PRIVATE ${LINT_WASM_FORCE_INCLUDES})
endif()

set(ETX_RADIO_SRC "${EDGETX_SRC}/radio/src")
get_directory_property(ETX_INCLUDES DIRECTORY "${ETX_RADIO_SRC}" INCLUDE_DIRECTORIES)
get_directory_property(ETX_DEFS DIRECTORY "${ETX_RADIO_SRC}" COMPILE_DEFINITIONS)
get_target_property(ETX_IFACE_OPTS radiolib_native INTERFACE_COMPILE_OPTIONS)

set(BACKEND_NAME "edgetx-lint-${LINT_RADIO}-${EDGETX_TAG}")

# One function so the WebAssembly build can link the same objects twice.
function(lint_backend tgt)
  add_executable(${tgt}
    src/backend/main.cpp
    src/backend/linter.cpp
    src/backend/describe.cpp
    src/backend/simulate.cpp
    src/backend/json.cpp
    src/backend/schema.cpp
    src/backend/report.cpp
    src/backend/simu_stubs.cpp
    $<TARGET_OBJECTS:radiolib_native>
    $<TARGET_OBJECTS:simu_drivers>
  )
  target_include_directories(${tgt} PRIVATE
    ${ETX_INCLUDES}
    "${ETX_RADIO_SRC}/targets/simu"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/backend")
  target_compile_definitions(${tgt} PRIVATE
    ${ETX_DEFS}
    LINT_VERSION="${LINT_VERSION}"
    LINT_RADIO="${LINT_RADIO}"
    LINT_EDGETX_TAG="${EDGETX_TAG}")
  target_compile_options(${tgt} PRIVATE ${ETX_IFACE_OPTS} -Wno-unused-parameter)
  add_dependencies(${tgt} radiolib_native simu_drivers)
  target_link_libraries(${tgt} PRIVATE Threads::Threads)
  set_target_properties(${tgt} PROPERTIES OUTPUT_NAME ${BACKEND_NAME})
endfunction()

find_package(Threads REQUIRED)
lint_backend(edgetx-lint-backend)
set_target_properties(edgetx-lint-backend PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/libexec/edgetx-lint)
if(EMSCRIPTEN)
  # WebAssembly (experimental, docs/WASM.md), two flavours of the same objects:
  #   edgetx-lint-backend      Node, real file system (NODERAWFS): run_tests.py
  #                            runs it through a wrapper script
  #   edgetx-lint-backend-web  browser/worker ES module, in-memory files, run
  #                            by wasm/backend.mjs -> <build>/web/
  set(LINT_WASM_LINK -sALLOW_MEMORY_GROWTH=1 -sSTACK_SIZE=1048576 -sEXIT_RUNTIME=1)
  target_link_options(edgetx-lint-backend PRIVATE ${LINT_WASM_LINK} -sNODERAWFS=1)
  lint_backend(edgetx-lint-backend-web)
  target_link_options(edgetx-lint-backend-web PRIVATE ${LINT_WASM_LINK}
    -sENVIRONMENT=web,worker -sMODULARIZE=1 -sEXPORT_ES6=1
    -sEXPORT_NAME=createBackend -sINVOKE_RUN=0 "-sEXPORTED_RUNTIME_METHODS=callMain,FS")
  set_target_properties(edgetx-lint-backend-web PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/web)
else()
  # Release binaries should run on any recent glibc system without matching C++ runtime
  target_link_options(edgetx-lint-backend PRIVATE -static-libstdc++ -static-libgcc)
endif()

message(STATUS "edgetx-lint backend: ${BACKEND_NAME} (PCB=${PCB} PCBREV=${PCBREV})")
