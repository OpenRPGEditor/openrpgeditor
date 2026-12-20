add_library(ore_project STATIC
    ../librpgm/Database/ProjectFiles.cpp
    ../librpgm/Database/TileHelper.cpp
    ../librpgm/Utils/Log.cpp)
target_include_directories(ore_project PUBLIC ../librpgm ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ore_project PUBLIC nlohmann_json::nlohmann_json PRIVATE spdlog::spdlog)
add_executable(OpenRPGEditor
    Editor/App/Main.cpp
    Editor/Map/Tilemap/MapTiles.cpp
    Editor/App/Settings/SettingsDialog.cpp
    Editor/Database/TilesetEditor.cpp)
glacier_add_resources(OpenRPGEditor ../assets/editor.grc)
target_compile_definitions(OpenRPGEditor PRIVATE EDITOR_JSON)
target_link_libraries(OpenRPGEditor PRIVATE ore_project Glacier::UI glacier_example_assets)
set_target_properties(OpenRPGEditor PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")

add_executable(ore_project_test Tests/ProjectTest.cpp)
target_link_libraries(ore_project_test PRIVATE ore_project Glacier::UI)
add_test(NAME project_round_trip COMMAND ore_project_test "${CMAKE_CURRENT_BINARY_DIR}/fixture")
add_test(NAME editor_smoke COMMAND OpenRPGEditor --smoke "${CMAKE_CURRENT_BINARY_DIR}/fixture")
set_tests_properties(project_round_trip PROPERTIES FIXTURES_SETUP project)
set_tests_properties(editor_smoke PROPERTIES FIXTURES_REQUIRED project ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_RENDER_DRIVER=opengl")
