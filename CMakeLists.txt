cmake_minimum_required(VERSION 3.16)

project(NeuexpEngine LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)

set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_CXX_EXTENSIONS OFF)

option(BUILD_DEMOS "Build demonstration applications" ON)
option(NEUEXP_PREFER_HIGH_PERFORMANCE_GPU
    "Request the high-performance GPU on Windows hybrid systems (NVIDIA Optimus / AMD PowerXpress)" OFF)
include(CTest)

# Символы должны попасть в exe, поэтому макрос задаётся всем целям: platform_windows.cpp
# компилируется и в движок, и напрямую в часть платформенных тестов.
if(NEUEXP_PREFER_HIGH_PERFORMANCE_GPU AND NOT WIN32)
    message(STATUS "NEUEXP_PREFER_HIGH_PERFORMANCE_GPU is applied only on Windows.")
endif()
if(WIN32 AND NEUEXP_PREFER_HIGH_PERFORMANCE_GPU)
    add_compile_definitions(NEUEXP_PREFER_HIGH_PERFORMANCE_GPU=1)
endif()

add_library(stb_image STATIC EXCLUDE_FROM_ALL third_party/stb/stb_image_impl.cpp third_party/stb/decode_memory.cpp)
add_library(miniaudio STATIC EXCLUDE_FROM_ALL third_party/miniaudio/miniaudio_impl.cpp)

target_include_directories(stb_image SYSTEM PRIVATE third_party/stb)
target_include_directories(miniaudio SYSTEM PRIVATE third_party/miniaudio)

if(UNIX AND NOT APPLE)
    set(THREADS_PREFER_PTHREAD_FLAG TRUE)
    find_package(Threads REQUIRED)
    target_link_libraries(miniaudio PRIVATE Threads::Threads ${CMAKE_DL_LIBS} m)
endif()

add_library(project_warnings INTERFACE)
if(MSVC)
    target_compile_options(project_warnings INTERFACE /W4)
else()
    target_compile_options(project_warnings INTERFACE
        -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion)
endif()

# Движок собирается всегда и не зависит от демо и тестов.
add_subdirectory(engine)
add_subdirectory(platform)

if(BUILD_DEMOS)
    add_subdirectory(demos)
endif()

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
