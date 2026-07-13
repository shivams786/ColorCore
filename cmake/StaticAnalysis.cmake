function(colorcore_setup_clang_tidy)
    if(NOT COLORCORE_ENABLE_CLANG_TIDY)
        return()
    endif()

    find_program(COLORCORE_CLANG_TIDY_EXE NAMES clang-tidy)
    if(NOT COLORCORE_CLANG_TIDY_EXE)
        message(FATAL_ERROR "COLORCORE_ENABLE_CLANG_TIDY is ON, but clang-tidy was not found")
    endif()

    set(CMAKE_CXX_CLANG_TIDY "${COLORCORE_CLANG_TIDY_EXE}" PARENT_SCOPE)
endfunction()
