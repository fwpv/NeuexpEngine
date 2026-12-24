cmake_minimum_required(VERSION 3.16)

# При подключении из другого проекта этот каталог добавляется через add_subdirectory.
# Демо и тесты — инструменты разработки движка и нужны только в самостоятельной сборке.
set(NEUEXP_IS_TOP_LEVEL OFF)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(NEUEXP_IS_TOP_LEVEL ON)
endif()

project(NeuexpEngine LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)

set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_CXX_EXTENSIONS OFF)

option(NEUEXP_PREFER_HIGH_PERFORMANCE_GPU
    "Request the high-performance GPU on Windows hybrid systems (NVIDIA Optimus / AMD PowerXpress)" OFF)
if(NEUEXP_IS_TOP_LEVEL)
    option(BUILD_DEMOS "Build demonstration applications" ON)
    include(CTest)
endif()

# Символы должны попасть в exe, поэтому макрос задаётся всем целям: platform_windows.cpp
# компилируется и в движок, и напрямую в часть платформенных тестов.
if(NEUEXP_PREFER_HIGH_PERFORMANCE_GPU AND NOT WIN32)
    message(STATUS "NEUEXP_PREFER_HIGH_PERFORMANCE_GPU is applied only on Windows.")
endif()
if(WIN32 AND NEUEXP_PREFER_HIGH_PERFORMANCE_GPU)
    add_compile_definitions(NEUEXP_PREFER_HIGH_PERFORMANCE_GPU=1)
endif()

add_library(neuexpengine_stb_image STATIC EXCLUDE_FROM_ALL
    third_party/stb/stb_image_impl.cpp
    third_party/stb/decode_memory.cpp
)
add_library(neuexpengine_miniaudio STATIC EXCLUDE_FROM_ALL
    third_party/miniaudio/miniaudio_impl.cpp
)
# Используются только декодирование WAV и воспроизведение через движок miniaudio.
target_compile_definitions(neuexpengine_miniaudio PUBLIC
    MA_NO_ENCODING
    MA_NO_FLAC
    MA_NO_MP3
    MA_NO_VORBIS
    MA_NO_GENERATION
    MA_NO_RESOURCE_MANAGER
    MA_NO_CUSTOM
)
# dr_wav по умолчанию принимает до 256 каналов, а декодер miniaudio — до 254.
# Ограничение не даёт 255–256 каналам дойти до ошибки пост-инициализации, после
# которой miniaudio освобождает бэкенд повторно.
target_compile_definitions(neuexpengine_miniaudio PRIVATE MA_DR_WAV_MAX_CHANNELS=254)

target_include_directories(neuexpengine_stb_image SYSTEM PRIVATE third_party/stb)
target_include_directories(neuexpengine_miniaudio SYSTEM PRIVATE third_party/miniaudio)

if(UNIX AND NOT APPLE)
    set(THREADS_PREFER_PTHREAD_FLAG TRUE)
    find_package(Threads REQUIRED)
    target_link_libraries(neuexpengine_miniaudio PRIVATE Threads::Threads ${CMAKE_DL_LIBS} m)
endif()

add_library(neuexpengine_warnings INTERFACE)
if(MSVC)
    target_compile_options(neuexpengine_warnings INTERFACE /W4)
else()
    target_compile_options(neuexpengine_warnings INTERFACE
        -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion)
endif()

# Движок собирается всегда и не зависит от демо и тестов.
add_subdirectory(engine)
add_subdirectory(platform)

if(NEUEXP_IS_TOP_LEVEL)
    if(BUILD_DEMOS)
        add_subdirectory(demos)
    endif()

    if(BUILD_TESTING)
        add_subdirectory(tests)
    endif()
endif()
