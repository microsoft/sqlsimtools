cmake_minimum_required(VERSION 3.15)
cmake_policy(SET CMP0091 NEW)
project(tpcesimbuild VERSION 1.0.0 LANGUAGES CXX)

# Set C++ standard
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
include("${CMAKE_CURRENT_SOURCE_DIR}/../cmake/EGen.cmake")

# Find threading library (for parallel data loading)
set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)

# Platform-specific settings
if(WIN32)
    # Windows: Link against ODBC32 and SQL Server ODBC Driver SDK for BCP functions
    find_path(ODBC_DRIVER18_INCLUDE_DIR msodbcsql.h
        HINTS "$ENV{ProgramFiles}/Microsoft SQL Server/Client SDK/ODBC/180/SDK/Include")
    find_library(ODBC_DRIVER18_LIBRARY msodbcsql18
        HINTS "$ENV{ProgramFiles}/Microsoft SQL Server/Client SDK/ODBC/180/SDK/Lib/x64")
    if(NOT ODBC_DRIVER18_INCLUDE_DIR OR NOT ODBC_DRIVER18_LIBRARY)
        message(FATAL_ERROR "Install the x64 ODBC Driver 18 SDK, or set ODBC_DRIVER18_INCLUDE_DIR and ODBC_DRIVER18_LIBRARY.")
    endif()
    set(ODBC_LIBRARIES odbc32 "${ODBC_DRIVER18_LIBRARY}")
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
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
    src/odbc_helper.cpp
    src/schema_builder.cpp
    src/egen_loader.cpp
    src/tpce_tables.cpp
)

# Windows version resource
if(WIN32)
    list(APPEND SOURCES src/version.rc)
endif()

# Create executable
add_executable(tpcesimbuild ${SOURCES})
if(WIN32)
    target_include_directories(tpcesimbuild PRIVATE "${ODBC_DRIVER18_INCLUDE_DIR}")
endif()

# Link libraries
target_link_libraries(tpcesimbuild PRIVATE ${ODBC_LIBRARIES} Threads::Threads tpce_egen)

# Platform-specific linking (kept for compatibility but Threads::Threads handles this now)
if(UNIX AND NOT APPLE)
    # pthread is already linked via Threads::Threads
endif()

# Compiler warnings
if(MSVC)
    target_compile_options(tpcesimbuild PRIVATE /W4 /EHsc)
    
    # Use static runtime library for portability (no need for VC++ redistributable)
    set_property(TARGET tpcesimbuild PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
else()
    target_compile_options(tpcesimbuild PRIVATE -Wall -Wextra -pedantic)
endif()

# Build type
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "C++ Compiler: ${CMAKE_CXX_COMPILER}")
message(STATUS "Platform: ${CMAKE_SYSTEM_NAME}")

if(EXISTS "${CMAKE_SOURCE_DIR}/sql")
    add_custom_command(TARGET tpcesimbuild POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_SOURCE_DIR}/sql
        $<TARGET_FILE_DIR:tpcesimbuild>/sql
        COMMENT "Copying locally supplied SQL stored procedures to build directory"
    )
else()
    message(STATUS "Source-only checkout: SQL procedures are not included; offline builds remain available.")
endif()

if(WIN32)
    enable_testing()
    find_program(POWERSHELL_EXECUTABLE NAMES pwsh)
    if(NOT POWERSHELL_EXECUTABLE)
        message(FATAL_ERROR "PowerShell 7 (pwsh) is required for offline tests.")
    endif()
    add_executable(database-safety-tests testing/database-safety-tests.cpp)
    target_compile_options(database-safety-tests PRIVATE /W4 /EHsc)
    set_property(TARGET database-safety-tests PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_test(NAME database-safety COMMAND database-safety-tests)
    add_executable(egen-loader-tests
        src/egen_loader_test.cpp src/egen_loader.cpp src/odbc_helper.cpp src/tpce_tables.cpp)
    target_include_directories(egen-loader-tests PRIVATE "${ODBC_DRIVER18_INCLUDE_DIR}")
    target_compile_options(egen-loader-tests PRIVATE /W4 /EHsc)
    target_link_libraries(egen-loader-tests PRIVATE tpce_egen ${ODBC_LIBRARIES})
    set_property(TARGET egen-loader-tests PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_test(NAME egen-loader COMMAND egen-loader-tests "${EGEN_ROOT}/flat_in")
    add_test(NAME offline-cli COMMAND "${POWERSHELL_EXECUTABLE}" -NoProfile -File
        "${CMAKE_SOURCE_DIR}/offline-tests.ps1" -Executable $<TARGET_FILE:tpcesimbuild>)
endif()
