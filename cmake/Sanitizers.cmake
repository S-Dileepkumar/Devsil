# DevSil sanitizer options (adopted from eda-platform/example_structure_and_code)
# Enable: cmake -B build -DDEVSIL_SANITIZE=ON
option(DEVSIL_SANITIZE "Enable AddressSanitizer + UBSan" OFF)
if(DEVSIL_SANITIZE AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()
