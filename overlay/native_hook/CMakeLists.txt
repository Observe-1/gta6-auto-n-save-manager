cmake_minimum_required(VERSION 3.20)
project(vodka_autosave_hook LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(vodka_autosave_hook SHARED
    vodka_autosave_hook.cpp
    vodka_autosave_hook.h
)

target_link_libraries(vodka_autosave_hook PRIVATE psapi)
