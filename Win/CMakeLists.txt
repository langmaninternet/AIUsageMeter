cmake_minimum_required(VERSION 3.25)

project(AIUsageMeter VERSION 0.1.0 LANGUAGES CXX)
if(WIN32)
    enable_language(RC)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(AUM_BUILD_TESTS "Build unit tests" ON)
option(AUM_BUILD_APP "Build the Windows app (aum.exe)" ON)

if(MSVC)
    # Static CRT: một file exe chạy được không cần VC++ redist.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_compile_options(/W4 /permissive- /utf-8 /Zc:__cplusplus /EHsc)
    add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    # Tối ưu kích thước cho bản Release (mục tiêu exe < 2 MB).
    set(CMAKE_CXX_FLAGS_RELEASE "/O1 /Gy /Gw /GL /DNDEBUG")
    add_link_options("$<$<CONFIG:Release,MinSizeRel>:/LTCG;/OPT:REF;/OPT:ICF>")
endif()

add_subdirectory(src/core)

if(AUM_BUILD_APP AND WIN32)
    add_subdirectory(src)
endif()

if(AUM_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
