add_subdirectory(librpgm)
add_subdirectory(rubymarshal)

add_library(ore_script_types STATIC Editor/Scripting/ScriptTypes.cpp)
target_include_directories(ore_script_types PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(ore_script_types PUBLIC Glacier::UI)

add_library(ore_project STATIC
    Editor/Scripting/GameScriptTypes.cpp
    Editor/Map/MapDungeonDialog.cpp
    Editor/Map/SaveMapPresetDialog.cpp
    Editor/Map/MapPresetStore.cpp
    Editor/Map/MapPropertiesDialog.cpp
    Editor/Project/Git/GitDialog.cpp
    Editor/Project/Git/GitRepository.cpp
    Editor/Project/Git/GitProcess.cpp
    Editor/Map/MapSampleDialog.cpp
    Editor/Map/MapShiftDialog.cpp
    Editor/Map/MapTreeDocument.cpp
    Editor/Map/MapOperations.cpp
    Editor/Map/RegionEditor.cpp
    Editor/Map/RegionTools.cpp
    Editor/Map/RegionOverlay.cpp
    Editor/Map/RegionPolygon.cpp
    Editor/Project/MigrationDialog.cpp
    Editor/Logging/Log.cpp
    Editor/App/ProjectWorkspace.cpp
    Editor/Project/ResourceManager.cpp
    Editor/Map/RegionDefinitions.cpp
    Editor/Map/MapBrowser.cpp
    Editor/Project/ProjectFonts.cpp
    Editor/Project/ProjectMigration.cpp
    Editor/Map/EventPageExtras.cpp
    Editor/Map/Commands/CommandDocument.cpp
    Editor/Map/Tilemap/MapTiles.cpp
    Editor/App/Managers/ClipboardManager.cpp
    Editor/Map/Commands/CommandPicker.cpp
    Editor/Map/Commands/EventCommandDialog.cpp
    Editor/Map/Commands/CommandReference.cpp
    Editor/Map/Commands/MessageInputForm.cpp
    Editor/Map/Commands/ConditionalForm.cpp
    Editor/Map/Commands/VariableOperandForm.cpp
    Editor/Map/Commands/ShowTextForm.cpp
    Editor/Map/Commands/MoveRouteDialog.cpp
    Editor/Picker/AudioPicker.cpp
    Editor/Picker/ImagePicker.cpp
    Editor/Picker/MediaDirectory.cpp
    Editor/Picker/ObjectPicker.cpp
    Editor/Project/Sound.cpp
    Editor/Graphics/CellAnimation.cpp
    Editor/Graphics/HueRotation.cpp)
target_include_directories(ore_project PUBLIC librpgm ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ore_project PUBLIC librpgm Glacier::UI spdlog::spdlog PRIVATE ore_script_types SDL3::SDL3 PNG::PNG SDL3_mixer::SDL3_mixer)
add_executable(OpenRPGEditor
    Editor/App/Main.cpp
    Editor/Graphics/EffectPreview.cpp
    Editor/App/NoticeDialog.cpp
    Editor/App/PackageDialog.cpp
    Editor/App/EditorTools.cpp
    Editor/Scripting/Plugins/PluginEditor.cpp
    Editor/App/Settings/SettingsDialog.cpp
    Editor/App/FirstBoot/FirstBootWizard.cpp
    Editor/Map/EventDialog.cpp
    Editor/Map/EventImageBox.cpp
    Editor/Database/ItemEditor.cpp
    Editor/Database/ActorEditor.cpp
    Editor/Database/TilesetEditor.cpp)
glacier_add_resources(OpenRPGEditor assets/editor.grc)
file(GLOB ore_catalogs CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/i18n/locales/po/*.po")
foreach(catalog IN LISTS ore_catalogs)
  get_filename_component(locale "${catalog}" NAME_WE)
  glacier_add_translation(OpenRPGEditor "${catalog}" "${locale}")
endforeach()
option(ORE_LIVE_LAYOUTS "Edit running editor forms in Debug builds" ON)
if(ORE_LIVE_LAYOUTS)
  target_compile_definitions(OpenRPGEditor PRIVATE $<$<CONFIG:Debug>:ORE_LIVE_LAYOUTS=1>)
  target_compile_definitions(ore_project PRIVATE $<$<CONFIG:Debug>:ORE_LIVE_LAYOUTS=1>)
  target_sources(ore_project PRIVATE $<$<CONFIG:Debug>:Editor/App/LiveLayouts.cpp>)
  if(CMAKE_CONFIGURATION_TYPES OR CMAKE_BUILD_TYPE MATCHES "^[Dd][Ee][Bb][Uu][Gg]$")
    add_executable(ore_live_layouts_test ../tests/LiveLayoutsTest.cpp Editor/App/LiveLayouts.cpp)
    target_include_directories(ore_live_layouts_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(ore_live_layouts_test PRIVATE Glacier::UI nlohmann_json::nlohmann_json)
    glacier_add_resources(ore_live_layouts_test assets/editor.grc)
    add_test(NAME ore_live_layouts COMMAND ore_live_layouts_test CONFIGURATIONS Debug)
  endif()
endif()
option(ORE_COMPILE_LAYOUTS "Build the generated C++ alongside editor layouts" OFF)
if(ORE_COMPILE_LAYOUTS)
  glacier_compile_project(OpenRPGEditor)
  target_compile_definitions(OpenRPGEditor PRIVATE ORE_COMPILE_LAYOUTS=1)
endif()
target_compile_definitions(OpenRPGEditor PRIVATE EDITOR_JSON)
target_link_libraries(OpenRPGEditor PRIVATE ore_project Glacier::UI Glacier::Designer glacier_example_assets)
set_target_properties(OpenRPGEditor PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")

add_executable(ore_audio_device_test ../tests/AudioDeviceTest.cpp)
target_link_libraries(ore_audio_device_test PRIVATE ore_project SDL3::SDL3)
add_test(NAME audio_device COMMAND ore_audio_device_test)


add_executable(ore_atomic_test ../tests/AtomicFileTest.cpp)
target_link_libraries(ore_atomic_test PRIVATE librpgm)
add_test(NAME atomic_file COMMAND ${CMAKE_COMMAND}
    -DTEST=$<TARGET_FILE:ore_atomic_test> -P "${CMAKE_CURRENT_SOURCE_DIR}/../tests/AtomicFileTest.cmake")

add_executable(ore_cell_animation_test ../tests/CellAnimationTest.cpp)
target_link_libraries(ore_cell_animation_test PRIVATE ore_project PNG::PNG)
add_test(NAME cell_animation COMMAND ore_cell_animation_test)

add_executable(ore_actor_test ../tests/ActorTest.cpp)
target_link_libraries(ore_actor_test PRIVATE librpgm)
add_test(NAME actor_document COMMAND ore_actor_test "${CMAKE_CURRENT_BINARY_DIR}/test-actors.json")

add_executable(ore_package_test ../tests/PackageTest.cpp)
target_link_libraries(ore_package_test PRIVATE librpgm)
add_test(NAME package_manifest COMMAND ore_package_test "${CMAKE_CURRENT_BINARY_DIR}/package-test")

add_executable(ore_file_queue_test ../tests/FileQueueTest.cpp)
target_link_libraries(ore_file_queue_test PRIVATE librpgm)
add_test(NAME file_queue COMMAND ore_file_queue_test "${CMAKE_CURRENT_BINARY_DIR}/file-queue-test")
add_test(NAME file_queue_interrupt COMMAND ore_file_queue_test "${CMAKE_CURRENT_BINARY_DIR}/file-queue-recovery" --interrupt)
add_test(NAME file_queue_recover COMMAND ore_file_queue_test "${CMAKE_CURRENT_BINARY_DIR}/file-queue-recovery" --recover)
set_tests_properties(file_queue_interrupt PROPERTIES FIXTURES_SETUP interrupted_write)
set_tests_properties(file_queue_recover PROPERTIES FIXTURES_REQUIRED interrupted_write)
set_tests_properties(file_queue file_queue_interrupt file_queue_recover PROPERTIES TIMEOUT 30)
add_executable(ore_project_test ../tests/ProjectTest.cpp)
target_link_libraries(ore_project_test PRIVATE ore_project Glacier::UI)
add_test(NAME project_round_trip COMMAND ore_project_test "${CMAKE_CURRENT_BINARY_DIR}/fixture")
add_test(NAME editor_help COMMAND OpenRPGEditor --help)
set_tests_properties(editor_help PROPERTIES PASS_REGULAR_EXPRESSION "--animation-frame")
add_test(NAME editor_invalid_option COMMAND OpenRPGEditor --wrong-option)
set_tests_properties(editor_invalid_option PROPERTIES WILL_FAIL TRUE TIMEOUT 5)
add_test(NAME editor_smoke COMMAND OpenRPGEditor --smoke "${CMAKE_CURRENT_BINARY_DIR}/fixture")
set_tests_properties(project_round_trip PROPERTIES FIXTURES_SETUP project)
set_tests_properties(editor_smoke PROPERTIES FIXTURES_REQUIRED project ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_RENDER_DRIVER=opengl")
add_subdirectory("${PROJECT_SOURCE_DIR}/extern/angelscript/angelscript/projects/cmake" "${PROJECT_BINARY_DIR}/angelscript")
add_subdirectory("${PROJECT_SOURCE_DIR}/extern/angelscript_addon_cmake" "${PROJECT_BINARY_DIR}/addons")
add_library(ore_script INTERFACE)
target_include_directories(ore_script INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ore_script INTERFACE angelscript_addons)

set(ore_core_script "${CMAKE_CURRENT_SOURCE_DIR}/assets/plugins/ore.core/src/main.as")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${ore_core_script}")
file(READ "${ore_core_script}" ore_core_source)
configure_file(Editor/Scripting/Plugins/CoreScript.hpp.in generated/CoreScript.hpp @ONLY)
add_library(ore_plugin_ui STATIC
    Editor/Scripting/Plugins/PluginTypes.cpp
    Editor/Scripting/Plugins/PluginUi.cpp Editor/Scripting/Plugins/PluginMapTools.cpp
    Editor/Scripting/Plugins/PluginFiles.cpp Editor/Scripting/Plugins/PluginImages.cpp)
add_library(OpenRPGEditor::PluginUi ALIAS ore_plugin_ui)
target_include_directories(ore_plugin_ui PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(ore_plugin_ui PUBLIC librpgm ore_script Glacier::UI PRIVATE ore_script_types PNG::PNG nlohmann_json::nlohmann_json)
target_link_libraries(OpenRPGEditor PRIVATE ore_plugin_ui)
add_executable(ore_script_types_test ../tests/ScriptTypesTest.cpp)
target_link_libraries(ore_script_types_test PRIVATE ore_plugin_ui)
add_test(NAME script_types COMMAND ore_script_types_test)
add_executable(ore_plugin_ui_test ../tests/PluginUiTest.cpp)
target_link_libraries(ore_plugin_ui_test PRIVATE ore_plugin_ui)
add_test(NAME plugin_ui COMMAND ore_plugin_ui_test)
add_executable(ore_plugin_images_test ../tests/PluginImagesTest.cpp)
target_compile_definitions(ore_plugin_images_test PRIVATE ORE_EXAMPLE="${PROJECT_SOURCE_DIR}/ExamplePlugin/src")
target_link_libraries(ore_plugin_images_test PRIVATE ore_plugin_ui PNG::PNG)
add_test(NAME plugin_images COMMAND ore_plugin_images_test)

set(ore_manager_sources
    Editor/Scripting/Plugins/PluginManager.cpp
    Editor/Scripting/Plugins/PluginInfo.cpp
    Editor/Scripting/Plugins/PluginResolver.cpp)
target_sources(OpenRPGEditor PRIVATE ${ore_manager_sources})
add_executable(ore_plugin_manager_test ../tests/PluginManagerTest.cpp ${ore_manager_sources})
target_include_directories(ore_plugin_manager_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(ore_plugin_manager_test PRIVATE librpgm Glacier::UI nlohmann_json::nlohmann_json)
glacier_add_resources(ore_plugin_manager_test assets/editor.grc)
if(ORE_COMPILE_LAYOUTS)
    add_dependencies(ore_plugin_manager_test OpenRPGEditor)
    target_include_directories(ore_plugin_manager_test PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated/OpenRPGEditor")
    target_compile_definitions(ore_plugin_manager_test PRIVATE ORE_COMPILE_LAYOUTS=1)
endif()
add_test(NAME plugin_manager COMMAND ore_plugin_manager_test)

add_executable(ore_plugin_editor_test ../tests/PluginEditorTest.cpp Editor/Scripting/Plugins/PluginEditor.cpp)
target_link_libraries(ore_plugin_editor_test PRIVATE librpgm ore_plugin_ui)
if(ORE_COMPILE_LAYOUTS)
    add_dependencies(ore_plugin_editor_test OpenRPGEditor)
    target_include_directories(ore_plugin_editor_test PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated/OpenRPGEditor")
    target_compile_definitions(ore_plugin_editor_test PRIVATE ORE_COMPILE_LAYOUTS=1)
else()
    glacier_add_resources(ore_plugin_editor_test assets/editor.grc)
endif()
add_test(NAME plugin_editor COMMAND ore_plugin_editor_test)
set_tests_properties(plugin_editor PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_RENDER_DRIVER=opengl")

add_test(NAME editor_tools COMMAND OpenRPGEditor --smoke "${CMAKE_CURRENT_BINARY_DIR}/fixture" --design --debug-windows)
set_tests_properties(editor_tools PROPERTIES FIXTURES_REQUIRED project ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_RENDER_DRIVER=opengl")

add_executable(ore_bindings_test ../tests/BindingsTest.cpp)
target_link_libraries(ore_bindings_test PRIVATE ore_script)
add_test(NAME script_bindings COMMAND ore_bindings_test)

add_executable(ore_canvas_test ../tests/CanvasTest.cpp)
target_link_libraries(ore_canvas_test PRIVATE ore_project)
glacier_add_resources(ore_canvas_test assets/editor.grc)
add_test(NAME map_canvas COMMAND ore_canvas_test)

add_executable(ore_marshal_test ../tests/MarshalTest.cpp)
target_link_libraries(ore_marshal_test PRIVATE rubymarshal::rubymarshal)
add_test(NAME marshal_reader COMMAND ore_marshal_test)
add_library(ore_conversion STATIC
    Editor/Scripting/Import/Converter.cpp
    Editor/Scripting/Import/MarshalSource.cpp
    Editor/Scripting/Import/LcfSource.cpp)
target_link_libraries(ore_conversion PUBLIC ore_script nlohmann_json::nlohmann_json PRIVATE liblcf::liblcf pugixml::pugixml rubymarshal::rubymarshal)
add_executable(ore_convert Editor/Scripting/Import/Main.cpp)
target_link_libraries(ore_convert PRIVATE ore_conversion)
add_executable(ore_conversion_test ../tests/ConversionTest.cpp)
target_link_libraries(ore_conversion_test PRIVATE ore_conversion liblcf::liblcf)
add_test(NAME import_hooks COMMAND ore_conversion_test "${PROJECT_SOURCE_DIR}/scripts/import/lcf.as")
set_target_properties(ore_convert PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")

add_library(ore_game_debug STATIC Editor/Debug/GameDebug.cpp Editor/Debug/DebugMap.cpp Editor/Debug/DebugState.cpp)
target_include_directories(ore_game_debug PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(ore_game_debug PUBLIC Glacier::UI PRIVATE librpgm nlohmann_json::nlohmann_json)
option(ORE_GAME_DEBUGGER "Connect the game debugger to NW.js play tests" ON)
if(ORE_GAME_DEBUGGER)
    find_package(CURL 8.11 QUIET COMPONENTS WS)
endif()
if(ORE_GAME_DEBUGGER AND CURL_FOUND AND TARGET CURL::libcurl)
    set(debug_dir "${CMAKE_CURRENT_SOURCE_DIR}/Editor/Debug")
    set(inspector_header "${CMAKE_CURRENT_BINARY_DIR}/generated/OreInspectorScript.hpp")
    add_custom_command(OUTPUT "${inspector_header}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/generated"
        COMMAND ${CMAKE_COMMAND} "-DINPUT=${debug_dir}/ore_inspector.js" "-DOUTPUT=${inspector_header}" -P "${debug_dir}/EmbedScript.cmake"
        DEPENDS "${debug_dir}/ore_inspector.js" "${debug_dir}/EmbedScript.cmake"
        VERBATIM)
    target_sources(ore_game_debug PRIVATE "${debug_dir}/GameInspector.cpp" "${debug_dir}/WebSocketClient.cpp" "${inspector_header}")
    target_include_directories(ore_game_debug PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
    target_link_libraries(ore_game_debug PRIVATE CURL::libcurl)
    target_compile_definitions(ore_game_debug PUBLIC ORE_GAME_DEBUGGER=1)
else()
    message(STATUS "OpenRPGEditor: using the offline debugger. Live inspection requires libcurl 8.11+ with WebSocket support.")
    target_compile_definitions(ore_game_debug PUBLIC ORE_GAME_DEBUGGER=0)
endif()
target_link_libraries(OpenRPGEditor PRIVATE ore_game_debug)
add_executable(ore_game_debug_test ../tests/GameDebugTest.cpp)
target_link_libraries(ore_game_debug_test PRIVATE ore_game_debug)
add_test(NAME game_debug COMMAND ore_game_debug_test)
set_tests_properties(game_debug PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_RENDER_DRIVER=opengl")

add_executable(ore_debugmap_test ../tests/DebugMapTest.cpp)
target_link_libraries(ore_debugmap_test PRIVATE ore_game_debug nlohmann_json::nlohmann_json)
add_test(NAME debugmap COMMAND ore_debugmap_test)
add_executable(ore_debugstate_test ../tests/DebugStateTest.cpp)
target_link_libraries(ore_debugstate_test PRIVATE ore_game_debug nlohmann_json::nlohmann_json)
add_test(NAME debugstate COMMAND ore_debugstate_test)
add_executable(ore_asbuild Editor/Scripting/Tools/AsBuild.cpp)
set_target_properties(ore_asbuild PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
target_link_libraries(ore_asbuild PRIVATE librpgm ore_plugin_ui)
add_test(NAME plugin_compiler COMMAND ${CMAKE_COMMAND}
    -DASBUILD=$<TARGET_FILE:ore_asbuild> -P ${CMAKE_CURRENT_SOURCE_DIR}/../tests/AsBuildTest.cmake)
add_executable(ore_item_editor_test ../tests/ItemEditorTest.cpp Editor/Database/ItemEditor.cpp)
target_include_directories(ore_item_editor_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(ore_item_editor_test PRIVATE librpgm Glacier::UI nlohmann_json::nlohmann_json glacier_example_assets)
add_test(NAME item_editor COMMAND ore_item_editor_test)
add_executable(ore_effect_list_test ../tests/EffectListTest.cpp)
target_include_directories(ore_effect_list_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" librpgm)
target_link_libraries(ore_effect_list_test PRIVATE librpgm Glacier::UI nlohmann_json::nlohmann_json glacier_example_assets)
glacier_add_resources(ore_effect_list_test assets/editor.grc)
add_test(NAME effect_list COMMAND ore_effect_list_test)
set(editor_targets ore_effect_list_test ore_file_queue_test ore_item_editor_test ore_asbuild ore_plugin_manager_test ore_debugstate_test ore_debugmap_test ore_plugin_images_test ore_game_debug ore_game_debug_test ore_plugin_editor_test ore_package_test ore_conversion_test ore_conversion ore_convert rubymarshal ore_marshal_test ore_plugin_ui ore_plugin_ui_test librpgm ore_project OpenRPGEditor ore_project_test ore_bindings_test ore_canvas_test)
if(TARGET Effekseer)
    set(ORE_MZ_TEST_PROJECT "" CACHE PATH "Local MZ starter project for the optional effect rendering test")
    if(TARGET EffekseerRendererCommon)
        add_executable(ore_effect_geometry_test ../tests/EffectGeometryTest.cpp)
        target_include_directories(ore_effect_geometry_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
        target_link_libraries(ore_effect_geometry_test PRIVATE EffekseerRendererCommon Effekseer)
        list(APPEND editor_targets ore_effect_geometry_test)
        add_test(NAME mz_texture_wrapping COMMAND ore_effect_geometry_test)
        target_sources(OpenRPGEditor PRIVATE Editor/Graphics/EffectSpriteRenderer.cpp)
        target_link_libraries(OpenRPGEditor PRIVATE EffekseerRendererCommon)
        target_compile_definitions(OpenRPGEditor PRIVATE ORE_EFFECT_SPRITES=1)
        if(ORE_MZ_TEST_PROJECT)
            add_test(NAME mz_sprite_preview COMMAND ${CMAKE_COMMAND}
                -DEDITOR=$<TARGET_FILE:OpenRPGEditor> "-DPROJECT=${ORE_MZ_TEST_PROJECT}" -DSPRITES=ON
                -P "${CMAKE_CURRENT_SOURCE_DIR}/../tests/EffectPreview.cmake")
            set_tests_properties(mz_sprite_preview PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen")
        endif()
    endif()
    if(ORE_EFFEKSEER_GL AND TARGET EffekseerRendererGL)
        target_link_libraries(OpenRPGEditor PRIVATE EffekseerRendererGL OpenGL::GL)
        target_compile_definitions(OpenRPGEditor PRIVATE ORE_EFFECT_PREVIEW=1)
        if(ORE_MZ_TEST_PROJECT)
            add_test(NAME mz_effect_preview COMMAND ${CMAKE_COMMAND}
                -DEDITOR=$<TARGET_FILE:OpenRPGEditor> "-DPROJECT=${ORE_MZ_TEST_PROJECT}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/../tests/EffectPreview.cmake")
            set_tests_properties(mz_effect_preview PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen")
        endif()
    elseif(NOT TARGET EffekseerRendererCommon)
        message(STATUS "OpenRPGEditor: MZ runtime only. Effect previews require EffekseerRendererCommon or EffekseerRendererGL.")
    endif()
    add_executable(ore_effect_test ../tests/EffectTest.cpp)
    target_include_directories(ore_effect_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(ore_effect_test PRIVATE librpgm Effekseer nlohmann_json::nlohmann_json)
    add_test(NAME mz_effect_runtime COMMAND ore_effect_test)
    list(APPEND editor_targets ore_effect_test)
endif()

if(ORE_COMPILE_LAYOUTS)
  file(GLOB_RECURSE form_sources CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" Editor/*.ui.cpp)
  add_library(ore_forms STATIC ${form_sources})
  target_link_libraries(ore_forms PUBLIC Glacier::UI)
  target_link_libraries(ore_project PRIVATE ore_forms)
  target_compile_definitions(ore_project PRIVATE ORE_COMPILE_LAYOUTS=1)
  if(ORE_LIVE_LAYOUTS AND GLACIER_DEV_LAYOUTS)
    set(declarations "")
    set(entries "")
    foreach(form IN LISTS form_sources)
      get_filename_component(name "${form}" NAME_WE)
      get_filename_component(directory "${form}" DIRECTORY)
      string(APPEND declarations "#include \"${directory}/${name}.ui.hpp\"\n")
      string(APPEND entries "  if (name == \"${name}\") return glacier::generated::${name}.toJson();\n")
    endforeach()
    file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/LiveFormSources.hpp"
      CONTENT "${declarations}static std::string compiledForm(std::string_view name) {\n${entries}  return {};\n}\n")
    target_include_directories(ore_project PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    if(TARGET ore_live_layouts_test)
      target_include_directories(ore_live_layouts_test PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
      target_compile_definitions(ore_live_layouts_test PRIVATE ORE_COMPILE_LAYOUTS=1)
      target_link_libraries(ore_live_layouts_test PRIVATE ore_forms)
    endif()
  endif()
  list(APPEND editor_targets ore_forms)
  target_link_libraries(OpenRPGEditor PRIVATE ore_forms)
  target_link_libraries(ore_item_editor_test PRIVATE ore_forms)
  target_link_libraries(ore_plugin_editor_test PRIVATE ore_forms)
  target_link_libraries(ore_plugin_manager_test PRIVATE ore_forms)
  target_compile_definitions(ore_item_editor_test PRIVATE ORE_COMPILE_LAYOUTS=1)
  add_test(NAME generated_forms COMMAND ${CMAKE_COMMAND}
    -DGUIC=$<TARGET_FILE:guic> -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/checked-forms
    -P ${PROJECT_SOURCE_DIR}/cmake/CheckForms.cmake)
endif()

add_executable(ore_record_names_test ../tests/RecordNamesTest.cpp)
target_include_directories(ore_record_names_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" librpgm)
target_link_libraries(ore_record_names_test PRIVATE nlohmann_json::nlohmann_json)
list(APPEND editor_targets ore_record_names_test)
add_test(NAME record_names COMMAND ore_record_names_test)

add_executable(ore_project_fonts_test ../tests/ProjectFontsTest.cpp)
target_link_libraries(ore_project_fonts_test PRIVATE ore_project glacier_example_assets)
list(APPEND editor_targets ore_project_fonts_test)
add_test(NAME project_fonts COMMAND ore_project_fonts_test "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/mplus-1m-regular.ttf")

add_executable(ore_media_directory_test ../tests/MediaDirectoryTest.cpp)
target_link_libraries(ore_media_directory_test PRIVATE ore_project PNG::PNG)
glacier_add_resources(ore_media_directory_test assets/editor.grc)
list(APPEND editor_targets ore_media_directory_test)
add_test(NAME media_directory COMMAND ore_media_directory_test)

add_executable(ore_interaction_test ../tests/EditorInteractionTest.cpp
    Editor/App/Managers/ClipboardManager.cpp
    Editor/App/FirstBoot/FirstBootWizard.cpp
    Editor/App/Settings/SettingsDialog.cpp
    Editor/App/PackageDialog.cpp
    Editor/Database/ActorEditor.cpp
    Editor/Database/ItemEditor.cpp)
target_link_libraries(ore_interaction_test PRIVATE ore_project glacier_example_assets PNG::PNG)
glacier_add_resources(ore_interaction_test assets/editor.grc)
if(ORE_COMPILE_LAYOUTS)
  target_link_libraries(ore_interaction_test PRIVATE ore_forms)
  target_compile_definitions(ore_interaction_test PRIVATE ORE_COMPILE_LAYOUTS=1)
endif()
if(ORE_COMPILE_LAYOUTS)
  target_link_libraries(ore_effect_list_test PRIVATE ore_forms)
  target_compile_definitions(ore_effect_list_test PRIVATE ORE_COMPILE_LAYOUTS=1)
endif()
foreach(target IN ITEMS ore_interaction_test ore_item_editor_test ore_effect_list_test)
  target_sources(${target} PRIVATE Editor/Database/EffectList.cpp)
endforeach()
list(APPEND editor_targets ore_interaction_test)
add_test(NAME editor_interactions COMMAND ore_interaction_test)
if(UNIX AND NOT APPLE)
  set_tests_properties(editor_interactions PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_RENDER_DRIVER=opengl")
endif()

add_executable(ore_first_boot_test ../tests/FirstBootWizardTest.cpp Editor/App/FirstBoot/FirstBootWizard.cpp)
target_include_directories(ore_first_boot_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/librpgm")
target_link_libraries(ore_first_boot_test PRIVATE Glacier::UI)
if(ORE_COMPILE_LAYOUTS)
  target_link_libraries(ore_first_boot_test PRIVATE ore_forms)
  target_compile_definitions(ore_first_boot_test PRIVATE ORE_COMPILE_LAYOUTS=1)
else()
  glacier_add_resources(ore_first_boot_test assets/editor.grc)
endif()
list(APPEND editor_targets ore_first_boot_test)
add_test(NAME first_boot COMMAND ore_first_boot_test)


list(APPEND editor_targets ore_atomic_test ore_cell_animation_test)
add_executable(ore_database_pages_test ../tests/DatabasePagesTest.cpp Editor/Database/DatabasePages.cpp)
target_include_directories(ore_database_pages_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(ore_database_pages_test PRIVATE librpgm Glacier::UI)
list(APPEND editor_targets ore_database_pages_test)
add_test(NAME database_pages COMMAND ore_database_pages_test)

add_library(ore_animation_actions STATIC
    Editor/Database/AnimationActions.cpp
    Editor/Database/AnimationSampling.cpp)
target_include_directories(ore_animation_actions PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(ore_animation_actions PUBLIC nlohmann_json::nlohmann_json PRIVATE Glacier::UI)
add_executable(ore_animation_actions_test ../tests/AnimationActionsTest.cpp)
target_link_libraries(ore_animation_actions_test PRIVATE ore_animation_actions)
add_test(NAME animation_actions COMMAND ore_animation_actions_test)
list(APPEND editor_targets ore_animation_actions ore_animation_actions_test)

add_library(ore_database STATIC
    Editor/Database/BattleTest.cpp
    Editor/Database/DatabasePages.cpp
    Editor/Database/DatabasePageEditor.cpp
    Editor/Database/EffectList.cpp
    Editor/Database/ClassEditor.cpp
    Editor/Database/RecordEditor.cpp
    Editor/Database/RecordPickers.cpp
    Editor/Database/MappingEditor.cpp
    Editor/Database/TemplateEditor.cpp
    Editor/Database/TroopEditor.cpp
    Editor/Database/TroopLayout.cpp
    Editor/Database/GameConstants.cpp
    Editor/Database/ProjectTexts.cpp
    Editor/Database/SystemRecords.cpp
    Editor/Database/AnimationTimeline.cpp)
target_link_libraries(ore_database PUBLIC ore_project PRIVATE SDL3::SDL3)
target_link_libraries(OpenRPGEditor PRIVATE ore_database)
if(ORE_COMPILE_LAYOUTS)
  target_link_libraries(ore_database PRIVATE ore_forms)
  target_compile_definitions(ore_database PRIVATE ORE_COMPILE_LAYOUTS=1)
endif()
if(ORE_LIVE_LAYOUTS)
  target_compile_definitions(ore_database PRIVATE $<$<CONFIG:Debug>:ORE_LIVE_LAYOUTS=1>)
endif()
list(APPEND editor_targets ore_database)

function(ore_database_test name source)
  set(target ore_${name}_test)
  add_executable(${target} ../tests/${source}.cpp)
  target_link_libraries(${target} PRIVATE ore_database)
  if(NOT ORE_COMPILE_LAYOUTS)
    glacier_add_resources(${target} assets/editor.grc)
  endif()
  set(editor_targets ${editor_targets} ${target} PARENT_SCOPE)
  add_test(NAME ${name} COMMAND ${target})
endfunction()
ore_database_test(animation_timeline AnimationTimelineTest)
ore_database_test(system_records SystemRecordsTest)
ore_database_test(game_constants GameConstantsTest)
ore_database_test(project_texts ProjectTextsTest)
ore_database_test(class_editor ClassEditorTest)
ore_database_test(troop_editor TroopEditorTest)
ore_database_test(battle_launch BattleLaunchTest)
target_sources(ore_battle_launch_test PRIVATE Editor/Database/TilesetEditor.cpp Editor/Database/ActorEditor.cpp Editor/Database/ItemEditor.cpp)
target_compile_definitions(ore_battle_launch_test PRIVATE EDITOR_JSON)
if(ORE_COMPILE_LAYOUTS)
  target_link_libraries(ore_battle_launch_test PRIVATE ore_forms)
  target_compile_definitions(ore_battle_launch_test PRIVATE ORE_COMPILE_LAYOUTS=1)
endif()
ore_database_test(template_editor TemplateEditorTest)
ore_database_test(mapping_editor MappingEditorTest)
ore_database_test(record_editor RecordEditorTest)

add_executable(ore_project_workspace_test ../tests/ProjectWorkspaceTest.cpp)
target_link_libraries(ore_project_workspace_test PRIVATE ore_project)
list(APPEND editor_targets ore_project_workspace_test)
add_test(NAME project_workspace COMMAND ore_project_workspace_test)

add_executable(ore_project_settings_test ../tests/ProjectSettingsTest.cpp)
target_link_libraries(ore_project_settings_test PRIVATE librpgm)
list(APPEND editor_targets ore_project_settings_test)
add_test(NAME project_settings COMMAND ore_project_settings_test)

add_executable(ore_project_migration_test ../tests/ProjectMigrationTest.cpp)
target_link_libraries(ore_project_migration_test PRIVATE ore_project)
list(APPEND editor_targets ore_project_migration_test)
add_test(NAME project_migration COMMAND ore_project_migration_test)

add_executable(ore_rpg_equations_test ../tests/RPGEquationsTest.cpp)
target_link_libraries(ore_rpg_equations_test PRIVATE librpgm)
list(APPEND editor_targets ore_rpg_equations_test)
add_test(NAME rpg_equations COMMAND ore_rpg_equations_test)

add_executable(ore_class_parameters_test ../tests/ClassParametersTest.cpp)
target_link_libraries(ore_class_parameters_test PRIVATE librpgm)
list(APPEND editor_targets ore_class_parameters_test)
add_test(NAME class_parameters COMMAND ore_class_parameters_test)

add_executable(ore_designer_registration_test ../tests/DesignerRegistrationTest.cpp)
target_link_libraries(ore_designer_registration_test PRIVATE ore_project)
if(NOT ORE_COMPILE_LAYOUTS)
  glacier_add_resources(ore_designer_registration_test assets/editor.grc)
endif()
list(APPEND editor_targets ore_designer_registration_test)
add_test(NAME designer_registration COMMAND ore_designer_registration_test)
if(UNIX AND NOT APPLE)
  set_tests_properties(designer_registration PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_RENDER_DRIVER=opengl")
endif()

add_executable(ore_migration_dialog_test ../tests/MigrationDialogTest.cpp)
target_link_libraries(ore_migration_dialog_test PRIVATE ore_project)
if(NOT ORE_COMPILE_LAYOUTS)
  glacier_add_resources(ore_migration_dialog_test assets/editor.grc)
endif()
list(APPEND editor_targets ore_migration_dialog_test)
add_test(NAME migration_dialog COMMAND ore_migration_dialog_test)
if(UNIX AND NOT APPLE)
  set_tests_properties(migration_dialog PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_RENDER_DRIVER=opengl")
endif()

add_executable(ore_region_polygon_test ../tests/RegionPolygonTest.cpp)
target_link_libraries(ore_region_polygon_test PRIVATE ore_project)
list(APPEND editor_targets ore_region_polygon_test)
add_test(NAME region_polygon COMMAND ore_region_polygon_test)

add_executable(ore_region_editor_test ../tests/RegionEditorTest.cpp)
target_link_libraries(ore_region_editor_test PRIVATE ore_project)
if(NOT ORE_COMPILE_LAYOUTS)
  glacier_add_resources(ore_region_editor_test assets/editor.grc)
endif()
list(APPEND editor_targets ore_region_editor_test)
add_test(NAME region_editor COMMAND ore_region_editor_test)
if(UNIX AND NOT APPLE)
  set_tests_properties(region_editor PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_RENDER_DRIVER=opengl")
endif()

add_executable(ore_map_operations_test ../tests/MapOperationsTest.cpp)
target_link_libraries(ore_map_operations_test PRIVATE ore_project)
list(APPEND editor_targets ore_map_operations_test)
add_test(NAME map_operations COMMAND ore_map_operations_test)

add_executable(ore_map_tree_document_test ../tests/MapTreeDocumentTest.cpp)
target_link_libraries(ore_map_tree_document_test PRIVATE ore_project)
list(APPEND editor_targets ore_map_tree_document_test)
add_test(NAME map_tree_document COMMAND ore_map_tree_document_test)

add_executable(ore_map_shift_test ../tests/MapShiftDialogTest.cpp)
target_link_libraries(ore_map_shift_test PRIVATE ore_project)
if(NOT ORE_COMPILE_LAYOUTS)
  glacier_add_resources(ore_map_shift_test assets/editor.grc)
endif()
list(APPEND editor_targets ore_map_shift_test)
add_test(NAME map_shift COMMAND ore_map_shift_test)
if(UNIX AND NOT APPLE)
  set_tests_properties(map_shift PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_RENDER_DRIVER=opengl")
endif()

add_executable(ore_map_sample_test ../tests/MapSampleDialogTest.cpp)
target_link_libraries(ore_map_sample_test PRIVATE ore_project)
if(NOT ORE_COMPILE_LAYOUTS)
  glacier_add_resources(ore_map_sample_test assets/editor.grc)
endif()
list(APPEND editor_targets ore_map_sample_test)
add_test(NAME map_sample COMMAND ore_map_sample_test "${CMAKE_CURRENT_BINARY_DIR}/test-map-presets")
if(UNIX AND NOT APPLE)
  set_tests_properties(map_sample PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_RENDER_DRIVER=opengl")
endif()

add_executable(ore_git_repository_test ../tests/GitRepositoryTest.cpp)
target_link_libraries(ore_git_repository_test PRIVATE ore_project)
list(APPEND editor_targets ore_git_repository_test)
add_test(NAME git_repository COMMAND ore_git_repository_test)
set_tests_properties(git_repository PROPERTIES SKIP_RETURN_CODE 77)

add_executable(ore_git_dialog_test ../tests/GitDialogTest.cpp)
target_link_libraries(ore_git_dialog_test PRIVATE ore_project)
if(NOT ORE_COMPILE_LAYOUTS)
  glacier_add_resources(ore_git_dialog_test assets/editor.grc)
endif()
list(APPEND editor_targets ore_git_dialog_test)
add_test(NAME git_dialog COMMAND ore_git_dialog_test)
if(UNIX AND NOT APPLE)
  set_tests_properties(git_dialog PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_RENDER_DRIVER=opengl")
endif()
set_tests_properties(git_dialog PROPERTIES SKIP_RETURN_CODE 77)

add_executable(ore_map_properties_test ../tests/MapPropertiesTest.cpp)
target_link_libraries(ore_map_properties_test PRIVATE ore_project)
if(NOT ORE_COMPILE_LAYOUTS)
  glacier_add_resources(ore_map_properties_test assets/editor.grc)
endif()
list(APPEND editor_targets ore_map_properties_test)
add_test(NAME map_properties COMMAND ore_map_properties_test)
if(UNIX AND NOT APPLE)
  set_tests_properties(map_properties PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_RENDER_DRIVER=opengl")
endif()

add_executable(ore_map_preset_test ../tests/MapPresetTest.cpp)
target_link_libraries(ore_map_preset_test PRIVATE ore_project PNG::PNG)
if(NOT ORE_COMPILE_LAYOUTS)
  glacier_add_resources(ore_map_preset_test assets/editor.grc)
endif()
list(APPEND editor_targets ore_map_preset_test)
add_test(NAME map_preset COMMAND ore_map_preset_test)
if(UNIX AND NOT APPLE)
  set_tests_properties(map_preset PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_RENDER_DRIVER=opengl")
endif()

add_executable(ore_map_dungeon_test ../tests/MapDungeonDialogTest.cpp)
target_link_libraries(ore_map_dungeon_test PRIVATE ore_project)
if(NOT ORE_COMPILE_LAYOUTS)
  glacier_add_resources(ore_map_dungeon_test assets/editor.grc)
endif()
list(APPEND editor_targets ore_map_dungeon_test)
add_test(NAME map_dungeon COMMAND ore_map_dungeon_test)
if(UNIX AND NOT APPLE)
  set_tests_properties(map_dungeon PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_RENDER_DRIVER=opengl")
endif()

add_executable(ore_tileset_flags_test ../tests/TilesetFlagsTest.cpp)
target_link_libraries(ore_tileset_flags_test PRIVATE librpgm)
list(APPEND editor_targets ore_tileset_flags_test)
add_test(NAME tileset_flags COMMAND ore_tileset_flags_test)

add_executable(ore_model_defaults_test ../tests/ModelDefaultsTest.cpp)
target_link_libraries(ore_model_defaults_test PRIVATE librpgm)
list(APPEND editor_targets ore_model_defaults_test)
add_test(NAME model_defaults COMMAND ore_model_defaults_test)

add_library(ore_script_preview STATIC Editor/Scripting/Preview/ScriptPreview.cpp)
target_include_directories(ore_script_preview PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(ore_script_preview PRIVATE ore_quickjs PUBLIC nlohmann_json::nlohmann_json)
target_link_libraries(ore_game_debug PRIVATE ore_script_preview)
add_executable(ore_script_preview_test ../tests/ScriptPreviewTest.cpp)
target_link_libraries(ore_script_preview_test PRIVATE ore_script_preview)
list(APPEND editor_targets ore_script_preview ore_script_preview_test ore_script_types_test)
add_test(NAME script_preview COMMAND ore_script_preview_test)
set_tests_properties(script_preview PROPERTIES TIMEOUT 15)

add_executable(ore_game_script_types_test ../tests/GameScriptTypesTest.cpp)
target_link_libraries(ore_game_script_types_test PRIVATE ore_project)
glacier_add_resources(ore_game_script_types_test assets/editor.grc)
list(APPEND editor_targets ore_script_types ore_game_script_types_test)
add_test(NAME game_script_types COMMAND ore_game_script_types_test)

foreach(target IN LISTS editor_targets)
    target_compile_definitions(${target} PRIVATE JSON_NOEXCEPTION SPDLOG_NO_EXCEPTIONS FMT_EXCEPTIONS=0)
    if(MSVC)
        target_compile_options(${target} PRIVATE /EHs-c-)
    else()
        target_compile_options(${target} PRIVATE -fno-exceptions)
    endif()
endforeach()

add_executable(ore_event_commands_test ../tests/EventCommandsTest.cpp)
target_link_libraries(ore_event_commands_test PRIVATE ore_project)
add_test(NAME event_commands COMMAND ore_event_commands_test)

add_executable(ore_event_dialog_test ../tests/EventDialogTest.cpp
    Editor/Map/EventDialog.cpp
    Editor/Map/EventImageBox.cpp)
target_link_libraries(ore_event_dialog_test PRIVATE ore_project ore_plugin_ui)
target_compile_definitions(ore_event_dialog_test PRIVATE EDITOR_JSON)
glacier_add_resources(ore_event_dialog_test assets/editor.grc)
if(ORE_COMPILE_LAYOUTS)
  target_link_libraries(ore_event_dialog_test PRIVATE ore_forms)
  add_dependencies(ore_event_dialog_test OpenRPGEditor)
  target_include_directories(ore_event_dialog_test PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated/OpenRPGEditor")
  target_compile_definitions(ore_event_dialog_test PRIVATE ORE_COMPILE_LAYOUTS=1)
endif()
add_test(NAME event_dialog COMMAND ore_event_dialog_test)
if(UNIX AND NOT APPLE)
  set_tests_properties(event_dialog PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_RENDER_DRIVER=opengl")
endif()

add_executable(ore_color_test ../tests/ColorFormatterTest.cpp)
target_link_libraries(ore_color_test PRIVATE librpgm)
add_test(NAME command_colors COMMAND ore_color_test)

glacier_add_resources(ore_item_editor_test assets/editor.grc)


if(ORE_COMPILE_LAYOUTS)
  target_link_libraries(ore_game_debug PRIVATE ore_forms)
  target_compile_definitions(ore_game_debug PRIVATE ORE_COMPILE_LAYOUTS=1)
else()
  foreach(target IN ITEMS ore_game_debug_test ore_debugmap_test ore_debugstate_test)
    glacier_add_resources(${target} assets/editor.grc)
  endforeach()
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  include(GNUInstallDirs)
  set(ORE_EXECUTABLE OpenRPGEditor)
  configure_file(Manifests/App.desktop.in OpenRPGEditor.desktop @ONLY)
  install(TARGETS OpenRPGEditor RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  install(FILES "${CMAKE_CURRENT_BINARY_DIR}/OpenRPGEditor.desktop" DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
  install(FILES assets/icons/icon.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps RENAME OpenRPGEditor.svg)
  install(FILES assets/icons/ORE-LICENSE.txt DESTINATION ${CMAKE_INSTALL_DATADIR}/OpenRPGEditor RENAME icon-license.txt)
elseif(WIN32)
  target_sources(OpenRPGEditor PRIVATE Manifests/app.rc)
elseif(APPLE)
  set_source_files_properties(assets/icons/icon.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  target_sources(OpenRPGEditor PRIVATE assets/icons/icon.icns)
  set_target_properties(OpenRPGEditor PROPERTIES MACOSX_BUNDLE_ICON_FILE icon.icns)
endif()

get_target_property(editor_bundle OpenRPGEditor MACOSX_BUNDLE)
if(APPLE AND editor_bundle)
  set_source_files_properties("${ore_quickjs_license}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  target_sources(OpenRPGEditor PRIVATE "${ore_quickjs_license}")
elseif(WIN32 OR APPLE)
  include(GNUInstallDirs)
  add_custom_command(TARGET OpenRPGEditor POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${ore_quickjs_license}" "$<TARGET_FILE_DIR:OpenRPGEditor>/QuickJS-NG.LICENSE"
    VERBATIM)
  install(FILES "${ore_quickjs_license}" DESTINATION ${CMAKE_INSTALL_BINDIR})
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  install(FILES "${ore_quickjs_license}" DESTINATION ${CMAKE_INSTALL_DATADIR}/OpenRPGEditor)
endif()
