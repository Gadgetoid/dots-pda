cmake_minimum_required(VERSION 3.20)
project(dots_palm C)

include(Grimpalm)

get_filename_component(DOTS_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
execute_process(COMMAND git describe --tags --always --dirty
    WORKING_DIRECTORY ${DOTS_ROOT}
    OUTPUT_VARIABLE DOTS_VERSION
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET)
if(NOT DOTS_VERSION)
    set(DOTS_VERSION dev)
endif()

file(GLOB CORE_SOURCES ${DOTS_ROOT}/core/*.c)

option(DOTS_STARTUP_ALERTS "Show an alert at each step of starting up" OFF)
set(DOTS_DIAGNOSTICS "")
if(DOTS_STARTUP_ALERTS)
    set(DOTS_DIAGNOSTICS STARTUP_ALERTS)
endif()

grimpalm_add_executable(dots main.c audio.c ${CORE_SOURCES}
    NAME "Dots" CREATOR DtsP VERSION "${DOTS_VERSION}" OUTPUT Dots.prc
    ICON icon.png SMALL_ICON icon-small.png ${DOTS_DIAGNOSTICS})
target_compile_options(dots PRIVATE -O2)
target_compile_definitions(dots PRIVATE DOTS_VERSION="${DOTS_VERSION}")
if(DOTS_STARTUP_ALERTS)
    target_compile_definitions(dots PRIVATE DOTS_PALM_PROBE)
endif()
