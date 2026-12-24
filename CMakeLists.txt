cmake_minimum_required(VERSION 3.16)

find_program(MUSL_GCC musl-gcc)
if(NOT MUSL_GCC)
    message(FATAL_ERROR
        "musl-gcc not found. Set up musl-toolchain:\n"
        "  sudo apt install musl-tools musl-dev")
endif()
set(CMAKE_C_COMPILER "${MUSL_GCC}" CACHE FILEPATH "musl C compiler" FORCE)

project(ecmon LANGUAGES C)

if(NOT CMAKE_C_COMPILER MATCHES "musl")
    message(FATAL_ERROR
        "ecmon must be compile musl-gcc, а CMAKE_C_COMPILER = "
        "'${CMAKE_C_COMPILER}'. Remove build-dir and reconfigure.")
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

add_executable(ecmon ecmon.c)
target_compile_options(ecmon PRIVATE -Wall -Wextra -march=x86-64)
target_link_options(ecmon PRIVATE -static)

include(GNUInstallDirs)
install(TARGETS ecmon RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
