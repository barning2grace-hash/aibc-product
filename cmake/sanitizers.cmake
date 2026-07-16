function(aibc_apply_sanitizers target)
    if(NOT AIBC_ENABLE_ASAN AND NOT AIBC_ENABLE_UBSAN)
        return()
    endif()
    if(MSVC)
        message(FATAL_ERROR "AIBC sanitizers require GCC or Clang")
    endif()
    set(flags "")
    if(AIBC_ENABLE_ASAN)
        list(APPEND flags address)
    endif()
    if(AIBC_ENABLE_UBSAN)
        list(APPEND flags undefined)
    endif()
    list(JOIN flags "," sanitizer_list)
    target_compile_options(${target} PRIVATE
        "-fsanitize=${sanitizer_list}"
        -fno-omit-frame-pointer
        -fno-sanitize-recover=all
    )
    target_link_options(${target} PRIVATE
        "-fsanitize=${sanitizer_list}"
        -fno-omit-frame-pointer
        -fno-sanitize-recover=all
    )
endfunction()
