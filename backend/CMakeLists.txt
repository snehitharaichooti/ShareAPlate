cmake_minimum_required(VERSION 3.14)
project(ShareAPlate LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 9)
  message(FATAL_ERROR
    "ShareAPlate requires GCC 9 or newer; detected GCC ${CMAKE_CXX_COMPILER_VERSION}. "
    "Install a newer MinGW-w64 toolchain or use Visual Studio 2019/2022.")
endif()

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

if(MSVC)
  add_compile_options(/W4 /utf-8 /EHsc /bigobj)
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS NOMINMAX)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# ---------------------------------------------------------------------------
# Core library: models, storage and (from later phases) all algorithms.
# Shared by the server executable and the unit tests.
# ---------------------------------------------------------------------------
add_library(shareaplate_core STATIC
  src/TimeUtil.cpp
  src/FoodType.cpp
  src/Models.cpp
  src/DataStore.cpp
  src/Geo.cpp
  src/Graph.cpp
  src/HopcroftKarp.cpp
  src/Matcher.cpp
  src/MinCostFlow.cpp
  src/Optimizer.cpp
  src/RoutePlanner.cpp
  src/Service.cpp
  src/Server.cpp
)
target_include_directories(shareaplate_core PUBLIC include)
# Third-party headers are marked SYSTEM so their warnings do not flood the build.
target_include_directories(shareaplate_core SYSTEM PUBLIC third_party)

if(WIN32)
  # cpp-httplib needs Winsock and Windows 10+ API declarations.
  target_link_libraries(shareaplate_core PUBLIC ws2_32 crypt32)
  target_compile_definitions(shareaplate_core PUBLIC _WIN32_WINNT=0x0A00 WIN32_LEAN_AND_MEAN)
else()
  find_package(Threads REQUIRED)
  target_link_libraries(shareaplate_core PUBLIC Threads::Threads)
endif()

# ---------------------------------------------------------------------------
# Server executable
# ---------------------------------------------------------------------------
add_executable(shareaplate_server src/main.cpp)
target_link_libraries(shareaplate_server PRIVATE shareaplate_core)

# ---------------------------------------------------------------------------
# Unit tests  (run with: ctest --output-on-failure)
# ---------------------------------------------------------------------------
enable_testing()
set(SAP_TESTS test_models test_graph test_matching test_flow test_routes test_api)
foreach(t ${SAP_TESTS})
  add_executable(${t} tests/${t}.cpp)
  target_include_directories(${t} PRIVATE tests)
  target_link_libraries(${t} PRIVATE shareaplate_core)
  add_test(NAME ${t} COMMAND ${t})
endforeach()

# ---------------------------------------------------------------------------
# Benchmark (runtime scaling + solution quality). Run manually:
#   ./build/shareaplate_benchmark        (Windows: build\Release\shareaplate_benchmark.exe)
# ---------------------------------------------------------------------------
add_executable(shareaplate_benchmark tests/benchmark.cpp)
target_link_libraries(shareaplate_benchmark PRIVATE shareaplate_core)
