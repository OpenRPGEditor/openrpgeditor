add_library(librpgm STATIC
    ../librpgm/Database/ProjectFiles.cpp
    ../librpgm/Database/TileHelper.cpp
    ../librpgm/Utils/Log.cpp)
target_include_directories(librpgm PUBLIC ../librpgm)
target_link_libraries(librpgm PUBLIC nlohmann_json::nlohmann_json)

add_library(ore_project STATIC
    Editor/Logging/Log.cpp
    Editor/Project/ResourceManager.cpp
    Editor/Project/Sound.cpp
    Editor/Graphics/HueRotation.cpp)
target_include_directories(ore_project PUBLIC ../librpgm ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ore_project PUBLIC librpgm Glacier::UI spdlog::spdlog PRIVATE SDL3::SDL3 PNG::PNG SDL3_mixer::SDL3_mixer)
add_executable(OpenRPGEditor
    Editor/App/Main.cpp
    Editor/App/EditorTools.cpp
    Editor/Widgets/HeaderedGroupBox.cpp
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
add_subdirectory("${PROJECT_SOURCE_DIR}/extern/angelscript/angelscript/projects/cmake" "${PROJECT_BINARY_DIR}/angelscript")
add_subdirectory("${PROJECT_SOURCE_DIR}/extern/angelscript_addon_cmake" "${PROJECT_BINARY_DIR}/addons")
add_library(ore_script INTERFACE)
target_include_directories(ore_script INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ore_script INTERFACE angelscript_addons)

add_library(ore_plugin_ui STATIC Editor/Scripting/Plugins/PluginUi.cpp)
add_library(OpenRPGEditor::PluginUi ALIAS ore_plugin_ui)
target_link_libraries(ore_plugin_ui PUBLIC ore_script Glacier::UI PRIVATE nlohmann_json::nlohmann_json)
target_link_libraries(OpenRPGEditor PRIVATE ore_plugin_ui)
add_executable(ore_plugin_ui_test Tests/PluginUiTest.cpp)
target_link_libraries(ore_plugin_ui_test PRIVATE ore_plugin_ui)
add_test(NAME plugin_ui COMMAND ore_plugin_ui_test)
add_test(NAME editor_tools COMMAND OpenRPGEditor --smoke "${CMAKE_CURRENT_BINARY_DIR}/fixture" --design --debug-windows)
set_tests_properties(editor_tools PROPERTIES FIXTURES_REQUIRED project ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_RENDER_DRIVER=opengl")

add_executable(ore_bindings_test Tests/BindingsTest.cpp)
target_link_libraries(ore_bindings_test PRIVATE ore_script)
add_test(NAME script_bindings COMMAND ore_bindings_test)

add_executable(ore_canvas_test Tests/CanvasTest.cpp Editor/Map/Tilemap/MapTiles.cpp)
target_link_libraries(ore_canvas_test PRIVATE ore_project)
add_test(NAME map_canvas COMMAND ore_canvas_test)

add_executable(ore_marshal_test Tests/MarshalTest.cpp)
target_link_libraries(ore_marshal_test PRIVATE rubymarshal::rubymarshal)
add_test(NAME marshal_reader COMMAND ore_marshal_test)
add_library(ore_conversion STATIC
    Editor/Scripting/Import/Converter.cpp
    Editor/Scripting/Import/MarshalSource.cpp
    Editor/Scripting/Import/LcfSource.cpp)
target_link_libraries(ore_conversion PUBLIC ore_script nlohmann_json::nlohmann_json PRIVATE liblcf::liblcf pugixml::pugixml rubymarshal::rubymarshal)
add_executable(ore_convert Editor/Scripting/Import/Main.cpp)
target_link_libraries(ore_convert PRIVATE ore_conversion)
add_executable(ore_conversion_test Tests/ConversionTest.cpp)
target_link_libraries(ore_conversion_test PRIVATE ore_conversion liblcf::liblcf)
add_test(NAME import_hooks COMMAND ore_conversion_test "${PROJECT_SOURCE_DIR}/scripts/import/lcf.as")
set_target_properties(ore_convert PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")

set(editor_targets ore_conversion_test ore_conversion ore_convert rubymarshal ore_marshal_test ore_plugin_ui ore_plugin_ui_test librpgm ore_project OpenRPGEditor ore_project_test ore_bindings_test ore_canvas_test)
if(TARGET Effekseer)
    target_link_libraries(OpenRPGEditor PRIVATE Effekseer)
    add_executable(ore_effect_test Tests/EffectTest.cpp)
    target_link_libraries(ore_effect_test PRIVATE Effekseer)
    add_test(NAME mz_effect_runtime COMMAND ore_effect_test)
    list(APPEND editor_targets ore_effect_test)
endif()

foreach(target IN LISTS editor_targets)
    target_compile_definitions(${target} PRIVATE JSON_NOEXCEPTION SPDLOG_NO_EXCEPTIONS FMT_EXCEPTIONS=0)
    if(MSVC)
        target_compile_options(${target} PRIVATE /EHs-c-)
    else()
        target_compile_options(${target} PRIVATE -fno-exceptions)
    endif()
endforeach()

add_executable(ore_audio_device_test Tests/AudioDeviceTest.cpp)
target_link_libraries(ore_audio_device_test PRIVATE ore_project SDL3::SDL3)
add_test(NAME audio_device COMMAND ore_audio_device_test)
