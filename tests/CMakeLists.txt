add_executable(aibc_c_api_compile abi/test_c_api.c)
set_target_properties(aibc_c_api_compile PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_link_libraries(aibc_c_api_compile PRIVATE aibc)
aibc_apply_warnings(aibc_c_api_compile)
aibc_apply_sanitizers(aibc_c_api_compile)
add_test(NAME abi_c_api COMMAND aibc_c_api_compile)
set_tests_properties(abi_c_api PROPERTIES
    LABELS "abi"
    WORKING_DIRECTORY "$<TARGET_FILE_DIR:aibc>"
)

add_executable(aibc_cpp_wrapper_compile abi/test_cpp_wrapper.cpp)
set_target_properties(aibc_cpp_wrapper_compile PROPERTIES
    CXX_STANDARD 17 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO
)
target_link_libraries(aibc_cpp_wrapper_compile PRIVATE aibc_cpp)
aibc_apply_warnings(aibc_cpp_wrapper_compile)
aibc_apply_sanitizers(aibc_cpp_wrapper_compile)
add_test(NAME abi_cpp_wrapper COMMAND aibc_cpp_wrapper_compile)
set_tests_properties(abi_cpp_wrapper PROPERTIES
    LABELS "abi"
    WORKING_DIRECTORY "$<TARGET_FILE_DIR:aibc>"
)

set(AIBC_M0_BASELINE_INCLUDE "${CMAKE_CURRENT_SOURCE_DIR}/abi/baselines/m0/include")

add_executable(aibc_m0_c_client abi/m0_c_client.c)
set_target_properties(aibc_m0_c_client PROPERTIES
    C_STANDARD 11 C_STANDARD_REQUIRED YES C_EXTENSIONS NO
)
target_include_directories(aibc_m0_c_client PRIVATE "${AIBC_M0_BASELINE_INCLUDE}")
add_dependencies(aibc_m0_c_client aibc)
target_link_libraries(aibc_m0_c_client PRIVATE "$<TARGET_LINKER_FILE:aibc>")
aibc_apply_warnings(aibc_m0_c_client)
aibc_apply_sanitizers(aibc_m0_c_client)
add_test(NAME abi_m0_c_client_current_sdk
    COMMAND aibc_m0_c_client "$<TARGET_FILE:aibc_mock_decoder>"
)
set_tests_properties(abi_m0_c_client_current_sdk PROPERTIES
    LABELS "abi;compatibility"
    WORKING_DIRECTORY "$<TARGET_FILE_DIR:aibc>"
)

# The sources remain C11; Clang's instrumented C++ SDK additionally needs its C++ UBSan runtime.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang" AND AIBC_ENABLE_UBSAN)
    set_target_properties(aibc_c_api_compile aibc_m0_c_client PROPERTIES LINKER_LANGUAGE CXX)
endif()

add_executable(aibc_m0_cpp_client abi/m0_cpp_client.cpp)
set_target_properties(aibc_m0_cpp_client PROPERTIES
    CXX_STANDARD 17 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO
)
target_include_directories(aibc_m0_cpp_client PRIVATE "${AIBC_M0_BASELINE_INCLUDE}")
add_dependencies(aibc_m0_cpp_client aibc)
target_link_libraries(aibc_m0_cpp_client PRIVATE "$<TARGET_LINKER_FILE:aibc>")
aibc_apply_warnings(aibc_m0_cpp_client)
aibc_apply_sanitizers(aibc_m0_cpp_client)
add_test(NAME abi_m0_cpp_client_current_sdk
    COMMAND aibc_m0_cpp_client "$<TARGET_FILE:aibc_mock_decoder>"
)
set_tests_properties(abi_m0_cpp_client_current_sdk PROPERTIES
    LABELS "abi;compatibility"
    WORKING_DIRECTORY "$<TARGET_FILE_DIR:aibc>"
)

add_library(aibc_m0_compat_plugin MODULE abi/m0_plugin.cpp)
set_target_properties(aibc_m0_compat_plugin PROPERTIES
    PREFIX ""
    CXX_STANDARD 17 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO
)
target_include_directories(aibc_m0_compat_plugin PRIVATE "${AIBC_M0_BASELINE_INCLUDE}")
aibc_apply_warnings(aibc_m0_compat_plugin)
aibc_apply_sanitizers(aibc_m0_compat_plugin)
aibc_apply_hidden_visibility(aibc_m0_compat_plugin)
aibc_configure_exports(aibc_m0_compat_plugin
    "${CMAKE_SOURCE_DIR}/exports/aibc_mock_decoder.def"
    "${CMAKE_SOURCE_DIR}/exports/aibc_mock_decoder.map"
)

add_executable(aibc_current_host_m0_plugin abi/current_host_m0_plugin.cpp)
set_target_properties(aibc_current_host_m0_plugin PROPERTIES
    CXX_STANDARD 20 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO
)
target_link_libraries(aibc_current_host_m0_plugin PRIVATE aibc ${CMAKE_DL_LIBS})
aibc_apply_warnings(aibc_current_host_m0_plugin)
aibc_apply_sanitizers(aibc_current_host_m0_plugin)
add_test(NAME abi_current_host_m0_plugin
    COMMAND aibc_current_host_m0_plugin "$<TARGET_FILE:aibc_m0_compat_plugin>"
)
set_tests_properties(abi_current_host_m0_plugin PROPERTIES
    LABELS "abi;compatibility;integration"
    WORKING_DIRECTORY "$<TARGET_FILE_DIR:aibc>"
)

add_executable(aibc_m0_host_current_plugin abi/m0_host_current_plugin.cpp)
set_target_properties(aibc_m0_host_current_plugin PROPERTIES
    CXX_STANDARD 17 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO
)
target_include_directories(aibc_m0_host_current_plugin PRIVATE "${AIBC_M0_BASELINE_INCLUDE}")
target_link_libraries(aibc_m0_host_current_plugin PRIVATE ${CMAKE_DL_LIBS})
aibc_apply_warnings(aibc_m0_host_current_plugin)
aibc_apply_sanitizers(aibc_m0_host_current_plugin)
add_test(NAME abi_m0_host_current_plugin
    COMMAND aibc_m0_host_current_plugin "$<TARGET_FILE:aibc_mock_decoder>"
)
set_tests_properties(abi_m0_host_current_plugin PROPERTIES
    LABELS "abi;compatibility;integration"
)

add_executable(aibc_m0_abi_probe abi/m0_abi_probe.cpp)
set_target_properties(aibc_m0_abi_probe PROPERTIES
    CXX_STANDARD 17 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO
)
target_include_directories(aibc_m0_abi_probe PRIVATE "${AIBC_M0_BASELINE_INCLUDE}")
aibc_apply_warnings(aibc_m0_abi_probe)
aibc_apply_sanitizers(aibc_m0_abi_probe)

if(MSVC)
    set(AIBC_M0_ABI_PROFILE "windows-msvc")
elseif(MINGW)
    set(AIBC_M0_ABI_PROFILE "windows-mingw")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(AIBC_M0_ABI_PROFILE "linux")
else()
    set(AIBC_M0_ABI_PROFILE "")
endif()
if(AIBC_M0_ABI_PROFILE)
    add_test(NAME abi_m0_manifest
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/abi/test_m0_abi_manifest.py"
                --probe "$<TARGET_FILE:aibc_m0_abi_probe>"
                --manifest "${CMAKE_CURRENT_SOURCE_DIR}/abi/m0_abi_manifest.json"
                --profile "${AIBC_M0_ABI_PROFILE}"
                --baseline-root "${AIBC_M0_BASELINE_INCLUDE}"
                --sdk-allow "${CMAKE_SOURCE_DIR}/exports/aibc.allow"
                --plugin-allow "${CMAKE_SOURCE_DIR}/exports/aibc_mock_decoder.allow"
    )
    set_tests_properties(abi_m0_manifest PROPERTIES LABELS "abi;compatibility")
endif()

add_executable(aibc_m1_image_abi_probe abi/m1_image_abi_probe.cpp)
set_target_properties(aibc_m1_image_abi_probe PROPERTIES
    CXX_STANDARD 17 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO
)
target_include_directories(aibc_m1_image_abi_probe PRIVATE "${CMAKE_SOURCE_DIR}/include")
aibc_apply_warnings(aibc_m1_image_abi_probe)
aibc_apply_sanitizers(aibc_m1_image_abi_probe)
if(AIBC_M0_ABI_PROFILE)
    add_test(NAME abi_m1_image_manifest
        COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/abi/test_m1_image_abi_manifest.py"
                --probe "$<TARGET_FILE:aibc_m1_image_abi_probe>"
                --manifest "${CMAKE_CURRENT_SOURCE_DIR}/abi/m1_image_abi_manifest.json"
                --m0-manifest "${CMAKE_CURRENT_SOURCE_DIR}/abi/m0_abi_manifest.json"
                --profile "${AIBC_M0_ABI_PROFILE}"
                --sdk-allow "${CMAKE_SOURCE_DIR}/exports/aibc.allow"
                --plugin-allow "${CMAKE_SOURCE_DIR}/exports/aibc_mock_decoder.allow"
    )
    set_tests_properties(abi_m1_image_manifest PROPERTIES LABELS "abi;compatibility")
endif()

add_test(NAME abi_exports_m0_plugin
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/check_exports.py"
            --library "$<TARGET_FILE:aibc_m0_compat_plugin>"
            --allow "${CMAKE_SOURCE_DIR}/exports/aibc_mock_decoder.allow"
)
set_tests_properties(abi_exports_m0_plugin PROPERTIES LABELS "abi;compatibility")

add_executable(aibc_input_validation unit/test_input_validation.cpp)
target_link_libraries(aibc_input_validation PRIVATE aibc)
target_compile_features(aibc_input_validation PRIVATE cxx_std_20)
aibc_apply_warnings(aibc_input_validation)
aibc_apply_sanitizers(aibc_input_validation)
add_test(NAME unit_input_validation COMMAND aibc_input_validation)
set_tests_properties(unit_input_validation PROPERTIES
    LABELS "unit;negative"
    WORKING_DIRECTORY "$<TARGET_FILE_DIR:aibc>"
)

add_executable(aibc_image_foundations unit/test_image_foundations.cpp)
target_include_directories(aibc_image_foundations PRIVATE "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(aibc_image_foundations PRIVATE aibc_core)
target_compile_features(aibc_image_foundations PRIVATE cxx_std_20)
aibc_apply_warnings(aibc_image_foundations)
aibc_apply_sanitizers(aibc_image_foundations)
add_test(NAME unit_image_foundations COMMAND aibc_image_foundations)
set_tests_properties(unit_image_foundations PROPERTIES LABELS "unit;negative;concurrency")

add_executable(aibc_trace unit/test_trace.cpp)
target_include_directories(aibc_trace PRIVATE "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(aibc_trace PRIVATE aibc_core)
target_compile_features(aibc_trace PRIVATE cxx_std_20)
aibc_apply_warnings(aibc_trace)
aibc_apply_sanitizers(aibc_trace)
add_test(NAME unit_trace COMMAND aibc_trace)
set_tests_properties(unit_trace PROPERTIES LABELS "unit;negative")

add_executable(aibc_image_foundations_fuzz_smoke
    unit/test_image_foundations_fuzz_smoke.cpp
    "${CMAKE_SOURCE_DIR}/fuzz/fuzz_image_foundations.cpp"
)
target_include_directories(aibc_image_foundations_fuzz_smoke PRIVATE "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(aibc_image_foundations_fuzz_smoke PRIVATE aibc_core)
target_compile_features(aibc_image_foundations_fuzz_smoke PRIVATE cxx_std_20)
aibc_apply_warnings(aibc_image_foundations_fuzz_smoke)
aibc_apply_sanitizers(aibc_image_foundations_fuzz_smoke)
add_test(NAME fuzz_smoke_image_foundations COMMAND aibc_image_foundations_fuzz_smoke)
set_tests_properties(fuzz_smoke_image_foundations PROPERTIES LABELS "fuzz;negative")

add_executable(aibc_json_parser unit/test_json_parser.cpp)
target_link_libraries(aibc_json_parser PRIVATE aibc_app_support)
target_compile_features(aibc_json_parser PRIVATE cxx_std_20)
aibc_apply_warnings(aibc_json_parser)
aibc_apply_sanitizers(aibc_json_parser)
add_test(NAME unit_json_parser COMMAND aibc_json_parser)
set_tests_properties(unit_json_parser PROPERTIES LABELS "unit;negative")

add_executable(aibc_fixture_parser unit/test_fixture_parser.cpp)
target_link_libraries(aibc_fixture_parser PRIVATE aibc_app_support)
target_compile_features(aibc_fixture_parser PRIVATE cxx_std_20)
aibc_apply_warnings(aibc_fixture_parser)
aibc_apply_sanitizers(aibc_fixture_parser)
add_test(NAME unit_fixture_parser COMMAND aibc_fixture_parser)
set_tests_properties(unit_fixture_parser PROPERTIES LABELS "unit;negative")

add_executable(aibc_plugin_lifecycle integration/test_plugin_lifecycle.cpp)
target_link_libraries(aibc_plugin_lifecycle PRIVATE aibc ${CMAKE_DL_LIBS})
target_compile_features(aibc_plugin_lifecycle PRIVATE cxx_std_20)
aibc_apply_warnings(aibc_plugin_lifecycle)
aibc_apply_sanitizers(aibc_plugin_lifecycle)
add_test(NAME integration_plugin_lifecycle
    COMMAND aibc_plugin_lifecycle "$<TARGET_FILE:aibc_test_malformed_plugin>"
)
set_tests_properties(integration_plugin_lifecycle PROPERTIES LABELS "integration;abi")
set_tests_properties(integration_plugin_lifecycle PROPERTIES
    WORKING_DIRECTORY "$<TARGET_FILE_DIR:aibc>"
)

add_executable(aibc_mock_image_options integration/test_mock_image_options.cpp)
target_link_libraries(aibc_mock_image_options PRIVATE aibc)
target_compile_features(aibc_mock_image_options PRIVATE cxx_std_20)
aibc_apply_warnings(aibc_mock_image_options)
aibc_apply_sanitizers(aibc_mock_image_options)
add_test(NAME integration_mock_image_options
    COMMAND aibc_mock_image_options "$<TARGET_FILE:aibc_mock_decoder>"
)
set_tests_properties(integration_mock_image_options PROPERTIES
    LABELS "integration;abi"
    WORKING_DIRECTORY "$<TARGET_FILE_DIR:aibc>"
)

add_executable(aibc_trace_ownership integration/test_trace_ownership.cpp)
target_link_libraries(aibc_trace_ownership PRIVATE aibc)
target_compile_features(aibc_trace_ownership PRIVATE cxx_std_20)
aibc_apply_warnings(aibc_trace_ownership)
aibc_apply_sanitizers(aibc_trace_ownership)
add_test(NAME integration_trace_ownership
    COMMAND aibc_trace_ownership "$<TARGET_FILE:aibc_mock_decoder>"
)
set_tests_properties(integration_trace_ownership PROPERTIES
    LABELS "integration;abi;negative"
    WORKING_DIRECTORY "$<TARGET_FILE_DIR:aibc>"
)

function(aibc_add_conformance_plugin target thread_model)
    add_library(${target} MODULE plugins/conformance_plugin.cpp)
    target_include_directories(${target} PRIVATE "${CMAKE_SOURCE_DIR}/include")
    target_compile_features(${target} PRIVATE cxx_std_20)
    target_compile_definitions(${target} PRIVATE "AIBC_TEST_THREAD_MODEL=${thread_model}")
    set_target_properties(${target} PROPERTIES PREFIX "")
    aibc_apply_warnings(${target})
    aibc_apply_sanitizers(${target})
    aibc_apply_hidden_visibility(${target})
endfunction()

aibc_add_conformance_plugin(aibc_test_malformed_plugin AIBC_THREAD_MODEL_REENTRANT)
aibc_add_conformance_plugin(aibc_test_instance_plugin AIBC_THREAD_MODEL_INSTANCE_SERIAL)
aibc_add_conformance_plugin(aibc_test_global_plugin AIBC_THREAD_MODEL_GLOBAL_SERIAL)

function(aibc_add_bad_plugin target kind)
    add_library(${target} MODULE plugins/bad_plugin.cpp)
    target_include_directories(${target} PRIVATE "${CMAKE_SOURCE_DIR}/include")
    target_compile_features(${target} PRIVATE cxx_std_20)
    target_compile_definitions(${target} PRIVATE "AIBC_TEST_BAD_KIND=${kind}")
    set_target_properties(${target} PROPERTIES PREFIX "")
    aibc_apply_warnings(${target})
    aibc_apply_sanitizers(${target})
    aibc_apply_hidden_visibility(${target})
endfunction()

aibc_add_bad_plugin(aibc_test_short_table_plugin 1)
aibc_add_bad_plugin(aibc_test_null_callback_plugin 2)
aibc_add_bad_plugin(aibc_test_process_isolated_plugin 3)
aibc_add_bad_plugin(aibc_test_unknown_capability_plugin 4)
aibc_add_bad_plugin(aibc_test_invalid_thread_model_plugin 5)

add_executable(aibc_plugin_conformance integration/test_plugin_conformance.cpp)
target_link_libraries(aibc_plugin_conformance PRIVATE aibc)
target_compile_features(aibc_plugin_conformance PRIVATE cxx_std_20)
aibc_apply_warnings(aibc_plugin_conformance)
aibc_apply_sanitizers(aibc_plugin_conformance)
add_test(NAME integration_plugin_conformance
    COMMAND aibc_plugin_conformance
            "$<TARGET_FILE:aibc_test_malformed_plugin>"
            "$<TARGET_FILE:aibc_test_instance_plugin>"
            "$<TARGET_FILE:aibc_test_global_plugin>"
            "$<TARGET_FILE:aibc_test_short_table_plugin>"
            "$<TARGET_FILE:aibc_test_null_callback_plugin>"
            "$<TARGET_FILE:aibc_test_process_isolated_plugin>"
            "$<TARGET_FILE:aibc_test_unknown_capability_plugin>"
            "$<TARGET_FILE:aibc_test_invalid_thread_model_plugin>"
)
set_tests_properties(integration_plugin_conformance PROPERTIES
    LABELS "integration;abi;negative"
    WORKING_DIRECTORY "$<TARGET_FILE_DIR:aibc>"
    TIMEOUT 30
)

add_test(NAME integration_cli_schema
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/integration/test_cli_schema.py"
            --cli "$<TARGET_FILE:aibc_cli>"
            --plugin "$<TARGET_FILE:aibc_mock_decoder>"
            --schema-root "${CMAKE_SOURCE_DIR}/schemas/native"
)
set_tests_properties(integration_cli_schema PROPERTIES LABELS "integration;schema")

add_test(NAME negative_worker_protocol
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/negative/test_worker_protocol.py"
            --worker "$<TARGET_FILE:aibc_worker>"
            --plugin "$<TARGET_FILE:aibc_mock_decoder>"
            --schema-root "${CMAKE_SOURCE_DIR}/schemas/native"
)
set_tests_properties(negative_worker_protocol PROPERTIES LABELS "negative;integration")

add_test(NAME unit_plugin_package_checker
    COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_SOURCE_DIR}/tools/test_check_plugin_package.py"
            --tool "${CMAKE_SOURCE_DIR}/tools/check_plugin_package.py"
            --manifest-schema
            "${CMAKE_SOURCE_DIR}/schemas/plugin/decoder-plugin-package.v1.schema.json"
            --result-schema
            "${CMAKE_SOURCE_DIR}/schemas/plugin/decoder-plugin-package-check-result.v1.schema.json"
            --built-plugin "$<TARGET_FILE:aibc_mock_decoder>"
)
set_tests_properties(unit_plugin_package_checker PROPERTIES
    LABELS "unit;negative;policy;plugin"
    TIMEOUT 120
)

add_test(NAME unit_install_manifest
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/test_create_install_manifest.py"
            --tool "${CMAKE_SOURCE_DIR}/tools/create_install_manifest.py"
)
set_tests_properties(unit_install_manifest PROPERTIES LABELS "unit;negative;release")

add_test(NAME unit_source_revision_manifest
    COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_SOURCE_DIR}/tools/test_create_source_revision_manifest.py"
            --tool "${CMAKE_SOURCE_DIR}/tools/create_source_revision_manifest.py"
            --schema "${CMAKE_SOURCE_DIR}/schemas/release/source-revision-manifest.v1.schema.json"
)
set_tests_properties(unit_source_revision_manifest PROPERTIES
    LABELS "unit;negative;release"
    TIMEOUT 60
)

add_test(NAME unit_github_promotion_collection
    COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_SOURCE_DIR}/tools/test_create_github_promotion_collection.py"
            --tool "${CMAKE_SOURCE_DIR}/tools/create_github_promotion_collection.py"
            --schema "${CMAKE_SOURCE_DIR}/schemas/release/github-promotion-collection.v1.schema.json"
)
set_tests_properties(unit_github_promotion_collection PROPERTIES
    LABELS "unit;negative;release;policy"
    TIMEOUT 60
)

add_test(NAME policy_promotion_workflow
    COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_SOURCE_DIR}/tools/test_promotion_workflow.py"
            --workflow "${CMAKE_SOURCE_DIR}/.github/workflows/promotion-evidence.yml"
)
set_tests_properties(policy_promotion_workflow PROPERTIES LABELS "policy;release;negative")

add_test(NAME integration_release_metadata
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/integration/test_release_metadata.py"
            --root "${CMAKE_SOURCE_DIR}"
)
set_tests_properties(integration_release_metadata PROPERTIES LABELS "integration;release")

if(NOT AIBC_ENABLE_ASAN AND NOT AIBC_ENABLE_UBSAN)
    set(AIBC_RELEASE_PROFILE "")
    if(CMAKE_SIZEOF_VOID_P EQUAL 8 AND
       CMAKE_SYSTEM_PROCESSOR MATCHES "^(AMD64|amd64|x86_64)$")
        if(MSVC)
            set(AIBC_RELEASE_PROFILE "windows-msvc-x86_64")
        elseif(MINGW)
            set(AIBC_RELEASE_PROFILE "windows-mingw-x86_64")
        elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
            set(AIBC_RELEASE_PROFILE "linux-x86_64")
        endif()
    endif()
    set(AIBC_INSTALL_TEST_ARGUMENTS
        --cmake "${CMAKE_COMMAND}"
        --python "${Python3_EXECUTABLE}"
        --build-dir "${CMAKE_BINARY_DIR}"
        --source-dir "${CMAKE_SOURCE_DIR}"
        --consumer-source "${CMAKE_CURRENT_SOURCE_DIR}/package"
        --work-dir "${CMAKE_CURRENT_BINARY_DIR}/install-tree-$<CONFIG>"
        --manifest-tool "${CMAKE_SOURCE_DIR}/tools/create_install_manifest.py"
        --readiness-tool "${CMAKE_SOURCE_DIR}/tools/check_release_readiness.py"
        --release-policy "${CMAKE_SOURCE_DIR}/packaging/release-policy.v1.json"
        "--release-profile=${AIBC_RELEASE_PROFILE}"
        --generator "${CMAKE_GENERATOR}"
        --config "$<CONFIG>"
        --bindir "${CMAKE_INSTALL_BINDIR}"
    )
    if(CMAKE_BUILD_TYPE)
        list(APPEND AIBC_INSTALL_TEST_ARGUMENTS --build-type "${CMAKE_BUILD_TYPE}")
    endif()
    if(CMAKE_GENERATOR_PLATFORM)
        list(APPEND AIBC_INSTALL_TEST_ARGUMENTS --generator-platform "${CMAKE_GENERATOR_PLATFORM}")
    endif()
    if(CMAKE_GENERATOR_TOOLSET)
        list(APPEND AIBC_INSTALL_TEST_ARGUMENTS --generator-toolset "${CMAKE_GENERATOR_TOOLSET}")
    endif()
    if(CMAKE_MAKE_PROGRAM)
        list(APPEND AIBC_INSTALL_TEST_ARGUMENTS --make-program "${CMAKE_MAKE_PROGRAM}")
    endif()
    if(CMAKE_C_COMPILER)
        list(APPEND AIBC_INSTALL_TEST_ARGUMENTS --c-compiler "${CMAKE_C_COMPILER}")
    endif()
    if(CMAKE_CXX_COMPILER)
        list(APPEND AIBC_INSTALL_TEST_ARGUMENTS --cxx-compiler "${CMAKE_CXX_COMPILER}")
    endif()
    add_test(NAME integration_install_tree
        COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/integration/test_install_tree.py"
                ${AIBC_INSTALL_TEST_ARGUMENTS}
    )
    set_tests_properties(integration_install_tree PROPERTIES
        LABELS "integration;release;abi"
        TIMEOUT 180
    )
endif()

add_test(NAME policy_repository
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/check_policy.py"
            --root "${CMAKE_SOURCE_DIR}"
)
set_tests_properties(policy_repository PROPERTIES LABELS "policy")

add_test(NAME policy_release_readiness
    COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_SOURCE_DIR}/tools/test_check_release_readiness.py"
            --checker "${CMAKE_SOURCE_DIR}/tools/check_release_readiness.py"
            --root "${CMAKE_SOURCE_DIR}"
            --policy "${CMAKE_SOURCE_DIR}/packaging/release-policy.v1.json"
            --policy-schema "${CMAKE_SOURCE_DIR}/schemas/release/release-policy.v1.schema.json"
            --result-schema "${CMAKE_SOURCE_DIR}/schemas/release/release-readiness-result.v1.schema.json"
            --promotion-result-schema "${CMAKE_SOURCE_DIR}/schemas/release/release-readiness-result.v1.1.schema.json"
            --source-schema "${CMAKE_SOURCE_DIR}/schemas/release/source-revision-manifest.v1.schema.json"
            --source-tool "${CMAKE_SOURCE_DIR}/tools/create_source_revision_manifest.py"
)
set_tests_properties(policy_release_readiness PROPERTIES
    LABELS "policy;release;negative"
    TIMEOUT 120
)

add_test(NAME policy_secret_matcher
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/test_check_policy.py"
            --policy "${CMAKE_SOURCE_DIR}/tools/check_policy.py"
)
set_tests_properties(policy_secret_matcher PROPERTIES LABELS "policy;negative")
