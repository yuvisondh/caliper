cmake_minimum_required(VERSION 3.28)
project(caliper VERSION 0.0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)  # no C++ modules in this project
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_library(caliper_core
  src/ast.cpp
  src/compile.cpp
  src/diagnostic.cpp
  src/ir.cpp
  src/lexer.cpp
  src/mesh.cpp
  src/parser.cpp
  src/shapes.cpp
  src/source.cpp
  src/tape.cpp
  src/token.cpp
  src/types.cpp
  src/version.cpp
  src/wgsl.cpp)
target_include_directories(caliper_core PUBLIC src)
target_compile_definitions(caliper_core PRIVATE CALIPER_VERSION="${PROJECT_VERSION}")
target_compile_options(caliper_core PRIVATE -Wall -Wextra -Wpedantic)

if(EMSCRIPTEN)
  # Browser build: the compiler reports errors as values, so exceptions stay off.
  target_compile_options(caliper_core PUBLIC -fno-exceptions)

  add_executable(caliper_wasm bindings/wasm/bindings.cpp)
  target_link_libraries(caliper_wasm PRIVATE caliper_core)
  target_link_options(caliper_wasm PRIVATE
    -lembind
    -sEXPORT_ES6
    -sMODULARIZE
    -sENVIRONMENT=web,worker,node
    -sALLOW_MEMORY_GROWTH)
  set_target_properties(caliper_wasm PROPERTIES
    OUTPUT_NAME caliper
    SUFFIX .mjs
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/../packages/compiler-wasm/dist)
else()
  add_executable(caliper src/main.cpp)
  target_link_libraries(caliper PRIVATE caliper_core)

  include(CTest)
  if(BUILD_TESTING)
    include(FetchContent)
    FetchContent_Declare(Catch2
      GIT_REPOSITORY https://github.com/catchorg/Catch2.git
      GIT_TAG v3.16.1
      GIT_SHALLOW ON)
    FetchContent_MakeAvailable(Catch2)

    add_executable(caliper_tests
      tests/compile_test.cpp
      tests/diagnostic_test.cpp
      tests/golden_test.cpp
      tests/ir_test.cpp
      tests/lexer_test.cpp
      tests/mesh_test.cpp
      tests/parser_test.cpp
      tests/version_test.cpp
      tests/wgsl_test.cpp)
    target_link_libraries(caliper_tests PRIVATE caliper_core Catch2::Catch2WithMain)
    target_compile_definitions(caliper_tests PRIVATE
      CALIPER_GOLDEN_DIR="${CMAKE_SOURCE_DIR}/tests/golden"
      CALIPER_EXAMPLES_DIR="${CMAKE_SOURCE_DIR}/../examples")

    list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
    include(Catch)
    catch_discover_tests(caliper_tests)
  endif()
endif()
