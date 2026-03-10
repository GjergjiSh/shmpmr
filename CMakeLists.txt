cmake_minimum_required(VERSION 3.20)
project(shm_pmr CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Enable debug symbols for all builds
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -g")

add_subdirectory(lib)
add_subdirectory(app)
add_subdirectory(test)
add_subdirectory(ipc)
