add_library(shm_pmr STATIC
    SharedMonotonicResource.cpp
)

target_include_directories(shm_pmr
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_compile_options(shm_pmr
    PRIVATE
        -Wall -Wextra -O2
)
