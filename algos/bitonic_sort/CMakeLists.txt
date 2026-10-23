cmake_minimum_required(VERSION 3.12)

project(bitonic_sort LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(MPI REQUIRED)
find_package(caliper REQUIRED)
find_package(adiak REQUIRED)

add_executable(bitonic_sort main.cpp ../shared_funcs.cpp)
target_link_libraries(bitonic_sort PRIVATE MPI::MPI_CXX caliper adiak::adiak)
