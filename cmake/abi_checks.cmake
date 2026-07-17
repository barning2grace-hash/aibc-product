function(aibc_configure_exports target windows_def elf_map)
    if(WIN32)
        target_sources(${target} PRIVATE "${windows_def}")
        if(MSVC)
            target_link_options(${target} PRIVATE "/DEF:${windows_def}")
        endif()
    elseif(UNIX AND NOT APPLE)
        target_link_options(${target} PRIVATE
            "-Wl,--version-script=${elf_map}"
        )
        if(NOT (CMAKE_CXX_COMPILER_ID MATCHES "Clang" AND
                (AIBC_ENABLE_ASAN OR AIBC_ENABLE_UBSAN)))
            target_link_options(${target} PRIVATE -Wl,--no-undefined)
        endif()
    endif()
endfunction()
function(aibc_add_export_check sdk_target sdk_allow plugin_target plugin_allow)
    add_custom_target(check-exports
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/check_exports.py"
                --library "$<TARGET_FILE:${sdk_target}>" --allow "${sdk_allow}"
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/check_exports.py"
                --library "$<TARGET_FILE:${plugin_target}>" --allow "${plugin_allow}"
        DEPENDS ${sdk_target} ${plugin_target}
        VERBATIM
    )
    if(BUILD_TESTING)
        add_test(NAME abi_exports_sdk
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/check_exports.py"
                    --library "$<TARGET_FILE:${sdk_target}>" --allow "${sdk_allow}"
        )
        add_test(NAME abi_exports_plugin
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/check_exports.py"
                    --library "$<TARGET_FILE:${plugin_target}>" --allow "${plugin_allow}"
        )
        set_tests_properties(abi_exports_sdk abi_exports_plugin PROPERTIES LABELS "abi")
    endif()
endfunction()
