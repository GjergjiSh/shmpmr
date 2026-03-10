add_library(shm_pmr STATIC
    SharedMonotonicResource.cpp
)

target_include_directories(shm_pmr
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(shm_pmr
    PUBLIC pthread
)

target_compile_options(shm_pmr
    PRIVATE
        -Wall -Wextra -O2
)
