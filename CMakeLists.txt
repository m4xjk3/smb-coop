cmake_minimum_required(VERSION 3.16)
project(smb_coop LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(d3d9 SHARED
    src/dllmain.cpp
)

target_compile_definitions(d3d9 PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(d3d9 PRIVATE user32 ws2_32)

if(MSVC)
    target_link_options(d3d9 PRIVATE "/EXPORT:Direct3DCreate9=_ProxyDirect3DCreate9@4")
endif()
