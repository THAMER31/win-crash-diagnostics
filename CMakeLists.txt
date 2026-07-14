cmake_minimum_required(VERSION 3.20)
project(win_crash_diagnostics LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Warn on everything, treat warnings as errors.
add_compile_options(/W4 /WX)

# All sources share the same include path.
set(WCD_SOURCES
    src/seh_handler.cpp
    src/minidump_writer.cpp
    src/etw_consumer.cpp
    src/fault_reporter.cpp
)

# Static library so consumers can link without rebuilding.
add_library(wcd STATIC ${WCD_SOURCES})
target_include_directories(wcd PUBLIC include)
target_link_libraries(wcd PUBLIC dbghelp tdh advapi32)

# Demo executable.
add_executable(wcd_demo src/main.cpp)
target_link_libraries(wcd_demo PRIVATE wcd)
