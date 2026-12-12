cmake_minimum_required(VERSION 3.15)
cmake_policy(SET CMP0091 NEW)
project(tpcesim VERSION 1.0.0 LANGUAGES CXX)

# Set C++ standard
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
include("${CMAKE_CURRENT_SOURCE_DIR}/../cmake/EGen.cmake")

# Platform-specific settings
if(WIN32)
    # Windows: Link against ODBC32
    set(ODBC_LIBRARIES odbc32)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
    
    find_path(ODBC_DRIVER18_INCLUDE_DIR msodbcsql.h
        HINTS "$ENV{ProgramFiles}/Microsoft SQL Server/Client SDK/ODBC/180/SDK/Include")
    if(NOT ODBC_DRIVER18_INCLUDE_DIR)
        message(FATAL_ERROR "Install the ODBC Driver 18 SDK, or set ODBC_DRIVER18_INCLUDE_DIR.")
    endif()
else()
    # Linux: Find unixODBC
    find_package(ODBC REQUIRED)
    set(ODBC_LIBRARIES ${ODBC_LIBRARIES})
endif()

# Include directories
include_directories(${CMAKE_SOURCE_DIR}/include)

# Source files
set(SOURCES
    src/main.cpp
    src/odbc_connection.cpp
    src/workload_simulator.cpp
    src/metrics_collector.cpp
    src/egen_runtime.cpp
    src/egen_sql_adapter.cpp
    src/database_validator.cpp
)

# Windows version resource
if(WIN32)
    list(APPEND SOURCES src/version.rc)
endif()

# Create executable
add_executable(tpcesim ${SOURCES})
if(WIN32)
    target_include_directories(tpcesim PRIVATE "${ODBC_DRIVER18_INCLUDE_DIR}")
endif()

# Link libraries
target_link_libraries(tpcesim PRIVATE ${ODBC_LIBRARIES} tpce_egen)

# Platform-specific linking
if(UNIX AND NOT APPLE)
    target_link_libraries(tpcesim PRIVATE pthread)
endif()

# Compiler warnings
if(MSVC)
    target_compile_options(tpcesim PRIVATE /W4 /EHsc)
    
    # Phase 1 Optimization: Aggressive compiler optimizations for Release builds
    if(CMAKE_BUILD_TYPE STREQUAL "Release" OR NOT CMAKE_BUILD_TYPE)
        # Maximum optimization
        set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} /O2 /Ob2 /Oi /Ot /GL")
        set(CMAKE_EXE_LINKER_FLAGS_RELEASE "${CMAKE_EXE_LINKER_FLAGS_RELEASE} /LTCG")
        
        # Enable AVX2 if available (comment out if unsupported on target CPU)
        # set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} /arch:AVX2")
    endif()
    
    # Use static runtime library for portability (no need for VC++ redistributable)
    set_property(TARGET tpcesim PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
else()
    target_compile_options(tpcesim PRIVATE -Wall -Wextra -pedantic)
endif()

# Build type
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "C++ Compiler: ${CMAKE_CXX_COMPILER}")
message(STATUS "Platform: ${CMAKE_SYSTEM_NAME}")

if(WIN32)
    enable_testing()
    find_program(POWERSHELL_EXECUTABLE NAMES pwsh)
    if(NOT POWERSHELL_EXECUTABLE)
        message(FATAL_ERROR "PowerShell 7 (pwsh) is required for offline tests.")
    endif()
    add_executable(metrics-output-tests testing/metrics-output-tests.cpp src/metrics_collector.cpp)
    target_compile_options(metrics-output-tests PRIVATE /W4 /EHsc)
    set_property(TARGET metrics-output-tests PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_test(NAME offline-output COMMAND "${POWERSHELL_EXECUTABLE}" -NoProfile -File
        "${CMAKE_SOURCE_DIR}/offline-tests.ps1"
        -Executable $<TARGET_FILE:tpcesim> -MetricsExecutable $<TARGET_FILE:metrics-output-tests>)
    add_executable(egen-runtime-tests testing/egen-runtime-tests.cpp
        src/egen_runtime.cpp src/egen_sql_adapter.cpp src/odbc_connection.cpp
        src/metrics_collector.cpp)
    target_include_directories(egen-runtime-tests PRIVATE "${ODBC_DRIVER18_INCLUDE_DIR}")
    target_compile_options(egen-runtime-tests PRIVATE /W4 /EHsc)
    target_link_libraries(egen-runtime-tests PRIVATE tpce_egen ${ODBC_LIBRARIES})
    set_property(TARGET egen-runtime-tests PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_test(NAME egen-runtime COMMAND egen-runtime-tests "${EGEN_ROOT}/flat_in")
    set_tests_properties(egen-runtime PROPERTIES TIMEOUT 60)
endif()
