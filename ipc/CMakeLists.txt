cmake_minimum_required(VERSION 3.20)

# Check if rt library is available (needed for shm_open/shm_unlink on some systems)
find_library(RT_LIBRARY NAMES rt)

# Producer executable
add_executable(producer
    producer.cpp
)

target_link_libraries(producer
    PRIVATE shm_pmr
)

# Link to rt library if available; link pthread for process-shared synchronization
if(RT_LIBRARY)
    target_link_libraries(producer PRIVATE ${RT_LIBRARY})
endif()
target_link_libraries(producer PRIVATE pthread)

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
)

# Link to rt library if available; link pthread for process-shared synchronization
if(RT_LIBRARY)
    target_link_libraries(consumer PRIVATE ${RT_LIBRARY})
endif()
target_link_libraries(consumer PRIVATE pthread)

target_include_directories(consumer PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../lib)

target_compile_options(consumer
    PRIVATE
        -Wall -Wextra -Werror -O2 -g
)
