cmake_minimum_required(VERSION 3.24)

project(aibc VERSION 0.1.0 LANGUAGES C CXX)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_BUILD_RPATH_USE_ORIGIN ON)

include(CTest)
find_package(Python3 COMPONENTS Interpreter REQUIRED)

option(AIBC_WARNINGS_AS_ERRORS "Treat native warnings as errors" OFF)
option(AIBC_ENABLE_ASAN "Enable AddressSanitizer" OFF)
option(AIBC_ENABLE_UBSAN "Enable UndefinedBehaviorSanitizer" OFF)
option(AIBC_BUILD_FUZZERS "Build libFuzzer targets" OFF)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(warnings)
include(sanitizers)
include(visibility)
include(abi_checks)

if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
    add_link_options(/Brepro "/PDBALTPATH:%_PDB%")
elseif(MINGW)
    add_link_options(-Wl,--no-insert-timestamp)
endif()

add_library(aibc_core STATIC
    src/core/core.cpp
    src/core/image_foundations.cpp
    src/core/scan_options.cpp
    src/core/trace.cpp
    src/core/workspace.cpp
    src/plugin_host/plugin_host.cpp
)
set_target_properties(aibc_core PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED YES
    CXX_EXTENSIONS NO
)
target_include_directories(aibc_core
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
target_compile_features(aibc_core PRIVATE cxx_std_20)
aibc_apply_warnings(aibc_core)
aibc_apply_sanitizers(aibc_core)
aibc_apply_hidden_visibility(aibc_core)

if(UNIX AND NOT APPLE)
    target_link_libraries(aibc_core PRIVATE dl)
endif()

add_library(aibc SHARED src/c_api/aibc.cpp)
target_compile_definitions(aibc PRIVATE AIBC_BUILDING_DLL)
target_include_directories(aibc PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
    "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>"
)
target_link_libraries(aibc PRIVATE aibc_core)
target_compile_features(aibc PRIVATE cxx_std_20)
set_target_properties(aibc PROPERTIES
    EXPORT_NAME aibc
    VERSION 0.1.0
    SOVERSION 1
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED YES
    CXX_EXTENSIONS NO
)
if(WIN32)
    set_target_properties(aibc PROPERTIES PREFIX "")
endif()
aibc_apply_warnings(aibc)
aibc_apply_sanitizers(aibc)
aibc_apply_hidden_visibility(aibc)
aibc_configure_exports(aibc
    "${CMAKE_CURRENT_SOURCE_DIR}/exports/aibc.def"
    "${CMAKE_CURRENT_SOURCE_DIR}/exports/aibc.map"
)

add_library(aibc_cpp INTERFACE)
set_target_properties(aibc_cpp PROPERTIES EXPORT_NAME cpp)
target_include_directories(aibc_cpp INTERFACE
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
    "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>"
)
target_link_libraries(aibc_cpp INTERFACE aibc)
target_compile_features(aibc_cpp INTERFACE cxx_std_17)

add_library(aibc_mock_decoder MODULE plugins/mock/mock_plugin.cpp)
target_include_directories(aibc_mock_decoder PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(aibc_mock_decoder PRIVATE cxx_std_20)
set_target_properties(aibc_mock_decoder PROPERTIES
    PREFIX ""
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED YES
    CXX_EXTENSIONS NO
)
aibc_apply_warnings(aibc_mock_decoder)
aibc_apply_sanitizers(aibc_mock_decoder)
aibc_apply_hidden_visibility(aibc_mock_decoder)
aibc_configure_exports(aibc_mock_decoder
    "${CMAKE_CURRENT_SOURCE_DIR}/exports/aibc_mock_decoder.def"
    "${CMAKE_CURRENT_SOURCE_DIR}/exports/aibc_mock_decoder.map"
)

add_library(aibc_app_support STATIC
    src/common/fixture.cpp
    src/common/json.cpp
    src/common/responses.cpp
)
target_include_directories(aibc_app_support
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/common" "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
target_compile_features(aibc_app_support PRIVATE cxx_std_20)
set_target_properties(aibc_app_support PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED YES
    CXX_EXTENSIONS NO
)
aibc_apply_warnings(aibc_app_support)
aibc_apply_sanitizers(aibc_app_support)
aibc_apply_hidden_visibility(aibc_app_support)

add_executable(aibc_cli apps/aibc-cli/main.cpp)
set_target_properties(aibc_cli PROPERTIES
    OUTPUT_NAME aibc
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED YES
    CXX_EXTENSIONS NO
)
target_link_libraries(aibc_cli PRIVATE aibc_app_support aibc)
target_compile_features(aibc_cli PRIVATE cxx_std_20)
aibc_apply_warnings(aibc_cli)
aibc_apply_sanitizers(aibc_cli)

add_executable(aibc_worker apps/aibc-worker/main.cpp)
set_target_properties(aibc_worker PROPERTIES
    OUTPUT_NAME aibc-worker
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED YES
    CXX_EXTENSIONS NO
)
target_link_libraries(aibc_worker PRIVATE aibc_app_support aibc)
target_compile_features(aibc_worker PRIVATE cxx_std_20)
aibc_apply_warnings(aibc_worker)
aibc_apply_sanitizers(aibc_worker)

if(UNIX AND NOT APPLE)
    set_target_properties(aibc_cli aibc_worker PROPERTIES
        INSTALL_RPATH "$ORIGIN/../${CMAKE_INSTALL_LIBDIR}"
    )
endif()

aibc_add_export_check(aibc
    "${CMAKE_CURRENT_SOURCE_DIR}/exports/aibc.allow"
    aibc_mock_decoder
    "${CMAKE_CURRENT_SOURCE_DIR}/exports/aibc_mock_decoder.allow"
)

set(AIBC_INSTALL_CMAKEDIR "${CMAKE_INSTALL_LIBDIR}/cmake/AIBC")
if(WIN32)
    set(AIBC_INSTALL_PLUGINDIR "${CMAKE_INSTALL_BINDIR}/aibc/plugins")
else()
    set(AIBC_INSTALL_PLUGINDIR "${CMAKE_INSTALL_LIBDIR}/aibc/plugins")
endif()

configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/AIBCConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/cmake/AIBCConfig.cmake"
    INSTALL_DESTINATION "${AIBC_INSTALL_CMAKEDIR}"
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/cmake/AIBCConfigVersion.cmake"
    VERSION "${PROJECT_VERSION}"
    COMPATIBILITY SameMinorVersion
)

install(TARGETS aibc aibc_cpp
    EXPORT AIBCTargets
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}" COMPONENT Runtime
    LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}" COMPONENT Runtime
            NAMELINK_COMPONENT Development
    ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}" COMPONENT Development
    INCLUDES DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
)
install(TARGETS aibc_cli aibc_worker
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}" COMPONENT Runtime
)
install(TARGETS aibc_mock_decoder
    RUNTIME DESTINATION "${AIBC_INSTALL_PLUGINDIR}" COMPONENT MockPlugin
    LIBRARY DESTINATION "${AIBC_INSTALL_PLUGINDIR}" COMPONENT MockPlugin
)
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/include/aibc"
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
    COMPONENT Development
)
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/schemas/"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/aibc/schemas"
    COMPONENT Schemas
)
install(FILES
    README.md
    THIRD_PARTY_NOTICES.md
    docs/PACKAGING_AND_LICENSE_READINESS.md
    DESTINATION "${CMAKE_INSTALL_DATADIR}/doc/aibc"
    COMPONENT Documentation
)
install(EXPORT AIBCTargets
    FILE AIBCTargets.cmake
    NAMESPACE AIBC::
    DESTINATION "${AIBC_INSTALL_CMAKEDIR}"
    COMPONENT Development
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/cmake/AIBCConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/cmake/AIBCConfigVersion.cmake"
    DESTINATION "${AIBC_INSTALL_CMAKEDIR}"
    COMPONENT Development
)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

if(AIBC_BUILD_FUZZERS)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        message(FATAL_ERROR "AIBC_BUILD_FUZZERS requires Clang")
    endif()
    add_executable(fuzz_worker_json fuzz/fuzz_worker_json.cpp src/common/json.cpp)
    target_include_directories(fuzz_worker_json PRIVATE src/common)
    target_compile_features(fuzz_worker_json PRIVATE cxx_std_20)
    set_target_properties(fuzz_worker_json PROPERTIES
        CXX_STANDARD 20 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO
    )
    target_compile_options(fuzz_worker_json PRIVATE -fsanitize=fuzzer,address,undefined)
    target_link_options(fuzz_worker_json PRIVATE -fsanitize=fuzzer,address,undefined)
    aibc_apply_warnings(fuzz_worker_json)

    add_executable(fuzz_gray8_fixture fuzz/fuzz_gray8_fixture.cpp)
    target_link_libraries(fuzz_gray8_fixture PRIVATE aibc_app_support aibc)
    target_compile_features(fuzz_gray8_fixture PRIVATE cxx_std_20)
    set_target_properties(fuzz_gray8_fixture PROPERTIES
        CXX_STANDARD 20 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO
    )
    target_compile_options(fuzz_gray8_fixture PRIVATE -fsanitize=fuzzer,address,undefined)
    target_link_options(fuzz_gray8_fixture PRIVATE -fsanitize=fuzzer,address,undefined)
    aibc_apply_warnings(fuzz_gray8_fixture)

    add_executable(fuzz_image_foundations fuzz/fuzz_image_foundations.cpp)
    target_include_directories(fuzz_image_foundations PRIVATE src)
    target_link_libraries(fuzz_image_foundations PRIVATE aibc_core)
    target_compile_features(fuzz_image_foundations PRIVATE cxx_std_20)
    set_target_properties(fuzz_image_foundations PROPERTIES
        CXX_STANDARD 20 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO
    )
    target_compile_options(fuzz_image_foundations PRIVATE -fsanitize=fuzzer,address,undefined)
    target_link_options(fuzz_image_foundations PRIVATE -fsanitize=fuzzer,address,undefined)
    aibc_apply_warnings(fuzz_image_foundations)
endif()
