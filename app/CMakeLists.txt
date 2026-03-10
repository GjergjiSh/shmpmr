add_executable(shm_pmr_demo main.cpp)

target_link_libraries(shm_pmr_demo PRIVATE shm_pmr)

target_compile_options(shm_pmr_demo
    PRIVATE
        -Wall -Wextra -O2
)
