cmake_minimum_required(VERSION 3.20)
project(option_pricing VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(OPTION_PRICING_TESTS "Build the doctest suite" ON)
option(OPTION_PRICING_BENCHMARKS "Build the Google Benchmark targets" ON)
option(OPTION_PRICING_DOCS "Generate the Doxygen site" ON)

find_package(Threads REQUIRED)
include(FetchContent)

add_library(option_core
    src/contract.cpp
    src/black_scholes.cpp
    src/lattice.cpp
    src/monte_carlo.cpp)
target_include_directories(option_core PUBLIC include)
target_link_libraries(option_core PUBLIC Threads::Threads)
if(MSVC)
    target_compile_options(option_core PRIVATE /W4 /permissive-)
else()
    target_compile_options(option_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(option_pricer src/main.cpp)
target_link_libraries(option_pricer PRIVATE option_core)

if(OPTION_PRICING_TESTS)
    enable_testing()

    set(DOCTEST_WITH_TESTS OFF CACHE BOOL "" FORCE)
    set(DOCTEST_NO_INSTALL ON CACHE BOOL "" FORCE)
    FetchContent_Declare(doctest
        URL "${PROJECT_SOURCE_DIR}/third_party/archives/doctest-2.5.3.tar.gz"
        URL_HASH SHA256=174ebc4e769928959614789c5b4e9c3d0a0f81a62bb608756b127bfebfb21331
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_MakeAvailable(doctest)

    add_executable(option_tests
        tests/main.cpp
        tests/black_scholes_test.cpp
        tests/lattice_test.cpp
        tests/monte_carlo_test.cpp)
    target_link_libraries(option_tests PRIVATE option_core doctest::doctest)
    include("${doctest_SOURCE_DIR}/scripts/cmake/doctest.cmake")
    doctest_discover_tests(option_tests)

    find_package(Python3 3.8 COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME cli_contract
            COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/cli_test.py"
                    --binary "$<TARGET_FILE:option_pricer>")
    endif()
endif()

if(OPTION_PRICING_BENCHMARKS)
    set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
    set(BENCHMARK_ENABLE_GTEST_TESTS OFF CACHE BOOL "" FORCE)
    set(BENCHMARK_DOWNLOAD_DEPENDENCIES OFF CACHE BOOL "" FORCE)
    set(BENCHMARK_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
    set(BENCHMARK_ENABLE_WERROR OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(benchmark
        URL "${PROJECT_SOURCE_DIR}/third_party/archives/benchmark-1.9.5.tar.gz"
        URL_HASH SHA256=9631341c82bac4a288bef951f8b26b41f69021794184ece969f8473977eaa340
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_MakeAvailable(benchmark)

    add_executable(option_benchmark benchmarks/bench_methods.cpp)
    target_link_libraries(option_benchmark PRIVATE option_core benchmark::benchmark)
    add_custom_target(run_benchmarks
        COMMAND "$<TARGET_FILE:option_benchmark>" --benchmark_min_time=0.05s --benchmark_repetitions=3
        DEPENDS option_benchmark
        USES_TERMINAL
        COMMENT "Timing Black-Scholes, lattice and Monte Carlo pricing")
endif()

if(OPTION_PRICING_DOCS)
    find_package(Doxygen)
    if(DOXYGEN_FOUND)
        configure_file(Doxyfile.in "${CMAKE_BINARY_DIR}/Doxyfile" @ONLY)
        add_custom_target(docs
            COMMAND "${DOXYGEN_EXECUTABLE}" "${CMAKE_BINARY_DIR}/Doxyfile"
            WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
            USES_TERMINAL
            COMMENT "Building the Doxygen site")
    else()
        message(STATUS "Doxygen not found: the docs target is skipped")
    endif()
endif()
