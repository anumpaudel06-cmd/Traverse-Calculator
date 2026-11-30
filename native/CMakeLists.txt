cmake_minimum_required(VERSION 3.16)
project(traverse_core LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(traverse_core SHARED
    traverse_core.h
    traverse_core.cpp
)

target_compile_definitions(traverse_core PRIVATE TRAVERSE_CORE_EXPORTS)

if(MSVC)
    target_compile_options(traverse_core PRIVATE /W4 /O2 /fp:precise /utf-8)
    set_target_properties(traverse_core PROPERTIES OUTPUT_NAME "traverse_core" PREFIX "")
else()
    target_compile_options(traverse_core PRIVATE -Wall -Wextra -O2)
    set_target_properties(traverse_core PROPERTIES OUTPUT_NAME "traverse_core")
endif()