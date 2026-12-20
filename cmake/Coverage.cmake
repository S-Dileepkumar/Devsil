# DevSil host-code coverage options (adopted from eda-platform/example_structure_and_code)
# Enable: cmake -B build -DDEVSIL_COVERAGE=ON, then run ctest and gcov/lcov
option(DEVSIL_COVERAGE "Instrument host code with gcov" OFF)
if(DEVSIL_COVERAGE AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    add_compile_options(--coverage)
    add_link_options(--coverage)
endif()
