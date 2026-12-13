# Host unit tests for the Peak display firmware: pure code built with the
# host compiler, no ESP-IDF. See README.md and CycleIQ/peak#18.
#
#   cmake -S software/test/host -B build-host
#   cmake --build build-host
#   ctest --test-dir build-host --output-on-failure

cmake_minimum_required(VERSION 3.20)
project(peak_host_tests LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Debug)
endif()

option(PEAK_HOST_SANITIZERS "Build with AddressSanitizer and UBSan" ON)

set(firmware_dir "${CMAKE_CURRENT_SOURCE_DIR}/../..")

add_compile_options(-Wall -Wextra -Werror -pedantic)
if(PEAK_HOST_SANITIZERS)
  add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all
                      -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

# Firmware sources under test. Only pure code goes here: nothing that needs
# FreeRTOS, drivers or other ESP-IDF headers.
add_library(peak_esc_kt_frame STATIC
  "${firmware_dir}/components/esc/kt_frame.c")
target_include_directories(peak_esc_kt_frame
  PUBLIC "${firmware_dir}/components/esc")

# doctest, vendored single header. See software/docs/adr/0001-*.md.
add_library(doctest INTERFACE)
target_include_directories(doctest SYSTEM INTERFACE
  "${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest")

add_executable(peak_host_tests
  main.cpp
  esc/test_kt_frame.cpp)
target_link_libraries(peak_host_tests PRIVATE doctest peak_esc_kt_frame)

enable_testing()
add_test(NAME peak_host_tests COMMAND peak_host_tests)
