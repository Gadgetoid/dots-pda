cmake_minimum_required(VERSION 3.20)
project(dots C)

include(Grimace)

execute_process(COMMAND git describe --tags --always --dirty
    WORKING_DIRECTORY ${CMAKE_CURRENT_LIST_DIR}
    OUTPUT_VARIABLE DOTS_VERSION
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET)
if(NOT DOTS_VERSION)
    set(DOTS_VERSION dev)
endif()

file(GLOB CORE_SOURCES ${CMAKE_CURRENT_LIST_DIR}/core/*.c)

grimace_add_executable(dots OUTPUT Dots.exe ICON ce/dots.ico ce/main.c ce/audio.c ${CORE_SOURCES})
target_compile_options(dots PRIVATE -O2)
target_compile_definitions(dots PRIVATE DOTS_VERSION="${DOTS_VERSION}")

grimace_package("Dots" PROVIDER "Gadgetoid"
    TARGETS dots
    FILES assets/LICENSE-MonaSans
    SHORTCUTS dots "Dots")
