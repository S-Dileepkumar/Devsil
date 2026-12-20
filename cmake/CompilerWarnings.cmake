# DevSil compiler warning configuration
# Adopted from eda-platform/example_structure_and_code/cmake/CompilerWarnings.cmake

function(devsil_set_target_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /Wx)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
endfunction()