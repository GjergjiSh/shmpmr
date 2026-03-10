cmake_minimum_required(VERSION 3.20)

# Producer executable
add_executable(producer
    producer.cpp
)

target_link_libraries(producer
    PRIVATE shm_pmr
    PRIVATE rt  # Real-time library for shm_open/shm_unlink
)
target_include_directories(producer PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../lib)

target_compile_options(producer
    PRIVATE
        -Wall -Wextra -Werror -O2 -g
)

# Consumer executable
add_executable(consumer
    consumer.cpp
)

target_link_libraries(consumer
    PRIVATE shm_pmr
    PRIVATE rt  # Real-time library for shm_open
)
target_include_directories(consumer PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../lib)

target_compile_options(consumer
    PRIVATE
        -Wall -Wextra -Werror -O2 -g
)
