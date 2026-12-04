cmake_minimum_required(VERSION 3.16)
project(smb_coop LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(smb_coop SHARED
    src/dllmain.cpp
)

target_compile_definitions(smb_coop PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
