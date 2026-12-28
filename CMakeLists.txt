cmake_minimum_required(VERSION 3.25)
project(tad_ft LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)   # fail instead of silently falling back
set(CMAKE_CXX_EXTENSIONS OFF)         # pure ISO C++17, no compiler dialects
message(STATUS "Compiler: ${CMAKE_CXX_COMPILER_ID}, MSVC=${MSVC}")

# --- warnings (clang-cl takes MSVC-style flags; MSVC is true for clang-cl too)
add_library(tad_ft_warnings INTERFACE)
target_compile_options(tad_ft_warnings INTERFACE
$<IF:$<BOOL:${MSVC}>,/W4 /permissive-,-Wall -Wextra -Wpedantic>)

# --- components
add_subdirectory(libs)

# --- tests
include(CTest)                        # defines BUILD_TESTING (ON by default)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()