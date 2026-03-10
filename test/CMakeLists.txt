cmake_minimum_required(VERSION 3.20)

enable_testing()

# Test executable
add_executable(test_shm_pmr
    test_shared_monotonic_resource.cpp
)

target_link_libraries(test_shm_pmr PRIVATE shm_pmr)

target_compile_options(test_shm_pmr
    PRIVATE
        -Wall -Wextra -Werror -O2 -g
)

# Register tests
add_test(
    NAME SharedMonotonicResourceTests
    COMMAND test_shm_pmr
)
