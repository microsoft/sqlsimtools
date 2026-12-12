set(EGEN_ROOT "$ENV{TPC_EGEN_ROOT}" CACHE PATH "Extracted, separately licensed TPC-E EGen 1.14.0 kit")
if(NOT EXISTS "${EGEN_ROOT}/inc/CE.h" OR
   NOT EXISTS "${EGEN_ROOT}/InputFiles/src/DataFileManager.cpp" OR
   NOT EXISTS "${EGEN_ROOT}/EULA.txt")
    message(FATAL_ERROR
        "EGen 1.14.0 is required. Download and accept the TPC license, extract the kit, "
        "then run build.ps1 -EGenRoot <extracted-kit-directory>. No synthetic generator fallback is available.")
endif()

file(READ "${EGEN_ROOT}/Utilities/src/EGenVersion.cpp" egen_version_source)
foreach(component IN ITEMS "MajorVersion;1" "MinorVersion;14" "RevisionNumber;0" "BetaLevel;0")
    list(GET component 0 name)
    list(GET component 1 value)
    if(NOT egen_version_source MATCHES "iEGen${name}[ \t]*=[ \t]*${value}[ \t]*;")
        message(FATAL_ERROR "This adapter requires the final EGen 1.14.0 kit (unexpected ${name}).")
    endif()
endforeach()

# Compile the upstream sources in place; do not copy or relicense the TPC kit.
set(egen_source_names
    AddressTable BaseLogger CE CETxnInputGenerator CETxnMixGenerator ChargeTable
    CommissionRateTable CustomerSelection CustomerTable DM EGenGenerateAndLoad
    EGenLogFormatterTab ExchangeTable FlatFileLoader IndustryTable MEE MEEPriceBoard
    MEESecurity MEETickerTape MEETradingFloor Person SectorTable StatusTypeTable
    TaxRateTable TradeGen TradeTypeTable WheelTime ZipCodeTable)
set(egen_sources)
foreach(name IN LISTS egen_source_names)
    list(APPEND egen_sources "${EGEN_ROOT}/src/${name}.cpp")
endforeach()
foreach(name IN ITEMS DateTime Money Random condition error locking threading)
    list(APPEND egen_sources "${EGEN_ROOT}/Utilities/src/${name}.cpp")
endforeach()
# Fix only obsolete adjacent-macro tokenization in a build-local source copy.
# Preserve the upstream notice and version constants; never modify the kit.
string(REPLACE [[__DATE__" "__TIME__]] [[__DATE__ " " __TIME__]]
    egen_version_compat "${egen_version_source}")
string(REPLACE [[#include "../inc/EGenVersion.h"]] [[#include "EGenVersion.h"]]
    egen_version_compat "${egen_version_compat}")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/egen-compat/EGenVersion.cpp"
    CONTENT "${egen_version_compat}")
list(APPEND egen_sources "${CMAKE_CURRENT_BINARY_DIR}/egen-compat/EGenVersion.cpp")
file(GLOB egen_input_sources CONFIGURE_DEPENDS "${EGEN_ROOT}/InputFiles/src/*.cpp")
list(APPEND egen_sources ${egen_input_sources})

add_library(tpce_egen STATIC ${egen_sources})
target_include_directories(tpce_egen SYSTEM PUBLIC
    "${EGEN_ROOT}" "${EGEN_ROOT}/inc" "${EGEN_ROOT}/Utilities/inc" "${EGEN_ROOT}/InputFiles/inc")
target_compile_definitions(tpce_egen PUBLIC NOMINMAX _CRT_SECURE_NO_WARNINGS)
if(WIN32)
    target_compile_definitions(tpce_egen PUBLIC WIN32)
endif()
if(MSVC)
    # The unmodified 2015 kit predates UCRT snprintf and C++17's auto_ptr removal.
    target_compile_options(tpce_egen PUBLIC /FIcstdio)
    target_compile_definitions(tpce_egen PUBLIC _HAS_AUTO_PTR_ETC=1)
    target_compile_options(tpce_egen PRIVATE /EHsc /W0)
    set_property(TARGET tpce_egen PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
message(STATUS "Using separately supplied EGen 1.14.0: ${EGEN_ROOT}")
