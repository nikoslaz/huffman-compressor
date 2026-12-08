cmake_minimum_required(VERSION 3.16)
project(huffman CXX)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(huff main.cpp huffman.cpp)
target_compile_options(huff PRIVATE -Wall -Wextra)
target_compile_definitions(huff PRIVATE HUFF_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
find_package(Threads REQUIRED)
target_link_libraries(huff PRIVATE Threads::Threads)

enable_testing()
add_test(NAME roundtrip COMMAND ${CMAKE_SOURCE_DIR}/test.sh)
set_tests_properties(roundtrip PROPERTIES ENVIRONMENT "HUFF=$<TARGET_FILE:huff>")
