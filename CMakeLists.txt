cmake_minimum_required(VERSION 3.13)

include(cmake/rp2350b_sdk.cmake)
include(pico_sdk_import.cmake)

project(rp2350b_sdk C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

pico_sdk_init()
rp2350b_sdk_init()

add_subdirectory(examples)
