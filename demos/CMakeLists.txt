# Демонстрационные приложения и игры на движке: add_executable, линковка neuexpengine
# вместе с neuexpengine_entry_point и вывод в каталог сборки. Ресурсы из assets копирует
# цель demo_assets, её подключают только те демо, которые читают эти ресурсы.
add_executable(circle
    circle/game.cpp
    circle/entities.cpp
    circle/scene.cpp
)

if(WIN32)
    set_target_properties(circle PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

target_link_libraries(circle PRIVATE neuexpengine_entry_point neuexpengine neuexpengine_warnings)

set_target_properties(circle PROPERTIES OUTPUT_NAME circle_demo RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")

add_executable(input_demo input/main.cpp)
if(WIN32)
    set_target_properties(input_demo PROPERTIES WIN32_EXECUTABLE TRUE)
endif()
target_link_libraries(input_demo PRIVATE neuexpengine_entry_point neuexpengine neuexpengine_warnings)
set_target_properties(input_demo PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")

add_executable(cleanup_demo cleanup/main.cpp cleanup/game.cpp)
if(WIN32)
    set_target_properties(cleanup_demo PROPERTIES WIN32_EXECUTABLE TRUE)
endif()
target_link_libraries(cleanup_demo PRIVATE neuexpengine_entry_point neuexpengine neuexpengine_warnings)
set_target_properties(cleanup_demo PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")

add_executable(rendering_demo rendering/main.cpp)
if(WIN32)
    set_target_properties(rendering_demo PROPERTIES WIN32_EXECUTABLE TRUE)
endif()
target_link_libraries(rendering_demo PRIVATE neuexpengine_entry_point neuexpengine neuexpengine_warnings)
set_target_properties(rendering_demo PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")

set(DEMO_ASSET_DIRECTORY "${PROJECT_BINARY_DIR}/assets")
if(CMAKE_CONFIGURATION_TYPES)
    set(DEMO_ASSET_DIRECTORY "${PROJECT_BINARY_DIR}/$<CONFIG>/assets")
endif()
add_custom_target(demo_assets ALL
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "${PROJECT_SOURCE_DIR}/assets" "${DEMO_ASSET_DIRECTORY}")

add_executable(fonts_demo fonts/main.cpp)
if(WIN32)
    set_target_properties(fonts_demo PROPERTIES WIN32_EXECUTABLE TRUE)
endif()
target_link_libraries(fonts_demo PRIVATE neuexpengine_entry_point neuexpengine neuexpengine_warnings)
set_target_properties(fonts_demo PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
add_dependencies(fonts_demo demo_assets)

if(MSVC)
    target_compile_options(fonts_demo PRIVATE /utf-8)
endif()

add_executable(gui_demo gui/main.cpp gui/menu.cpp gui/scene.cpp gui/profile.cpp gui/ui_theme.cpp)
if(WIN32)
    set_target_properties(gui_demo PROPERTIES WIN32_EXECUTABLE TRUE)
endif()
target_link_libraries(gui_demo PRIVATE neuexpengine_entry_point neuexpengine neuexpengine_warnings)
set_target_properties(gui_demo PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
add_dependencies(gui_demo demo_assets)
if(MSVC)
    target_compile_options(gui_demo PRIVATE /utf-8)
endif()

add_executable(scene_demo scene/main.cpp scene/world.cpp)
if(WIN32)
    set_target_properties(scene_demo PROPERTIES WIN32_EXECUTABLE TRUE)
endif()
target_link_libraries(scene_demo PRIVATE neuexpengine_entry_point neuexpengine neuexpengine_warnings)
set_target_properties(scene_demo PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")

add_executable(collision_demo collision/main.cpp collision/world.cpp)
if(WIN32)
    set_target_properties(collision_demo PROPERTIES WIN32_EXECUTABLE TRUE)
endif()
target_link_libraries(collision_demo PRIVATE neuexpengine_entry_point neuexpengine neuexpengine_warnings)
set_target_properties(collision_demo PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")

add_executable(physics_demo physics/main.cpp physics/world.cpp)
if(WIN32)
    set_target_properties(physics_demo PROPERTIES WIN32_EXECUTABLE TRUE)
endif()
target_link_libraries(physics_demo PRIVATE neuexpengine_entry_point neuexpengine neuexpengine_warnings)
set_target_properties(physics_demo PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")

add_executable(nehopio
    nehopio/main.cpp
    nehopio/game.cpp
    nehopio/level.cpp
    nehopio/tiles.cpp
    nehopio/player.cpp
    nehopio/assets.cpp
    nehopio/run.cpp
    nehopio/audio.cpp
)
if(WIN32)
    set_target_properties(nehopio PROPERTIES WIN32_EXECUTABLE TRUE)
endif()
target_link_libraries(nehopio PRIVATE neuexpengine_entry_point neuexpengine neuexpengine_warnings)
set_target_properties(nehopio PROPERTIES OUTPUT_NAME nehopio_demo RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
add_dependencies(nehopio demo_assets)
if(MSVC)
    target_compile_options(nehopio PRIVATE /utf-8)
endif()

add_executable(plume_siege
    plume_siege/main.cpp
    plume_siege/assets.cpp
    plume_siege/audio.cpp
    plume_siege/entities.cpp
    plume_siege/world.cpp
)
if(WIN32)
    set_target_properties(plume_siege PROPERTIES WIN32_EXECUTABLE TRUE)
endif()
target_link_libraries(plume_siege PRIVATE neuexpengine_entry_point neuexpengine neuexpengine_warnings)
set_target_properties(plume_siege PROPERTIES OUTPUT_NAME plume_siege_demo RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
add_dependencies(plume_siege demo_assets)
if(MSVC)
    target_compile_options(plume_siege PRIVATE /utf-8)
endif()

add_executable(vitrage
    vitrage/main.cpp
    vitrage/game.cpp
    vitrage/arena.cpp
    vitrage/arena_objects.cpp
    vitrage/effects.cpp
    vitrage/hud.cpp
    vitrage/level.cpp
    vitrage/menu.cpp
    vitrage/profile.cpp
    vitrage/assets.cpp
    vitrage/audio.cpp
)
if(WIN32)
    set_target_properties(vitrage PROPERTIES WIN32_EXECUTABLE TRUE)
endif()
target_link_libraries(vitrage PRIVATE neuexpengine_entry_point neuexpengine neuexpengine_warnings)
set_target_properties(vitrage PROPERTIES OUTPUT_NAME vitrage_demo RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
add_dependencies(vitrage demo_assets)
if(MSVC)
    target_compile_options(vitrage PRIVATE /utf-8)
endif()
