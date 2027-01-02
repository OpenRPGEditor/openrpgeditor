add_subdirectory(librpgm)
add_subdirectory(rubymarshal)

add_library(ore_script_types STATIC Editor/Scripting/ScriptTypes.cpp)
target_include_directories(ore_script_types PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(ore_script_types PUBLIC Glacier::UI)

add_library(ore_filenames STATIC
    Editor/Project/FilenameCheck.cpp
    Editor/Project/FilenameNormalizer.cpp
    Editor/Project/PluginExtensions.cpp
    Editor/Project/ProjectReferences.cpp)
target_include_directories(ore_filenames PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(ore_filenames PUBLIC librpgm)

add_library(ore_project STATIC
    Editor/Database/RPGEquations.cpp
    Editor/Scripting/Preview/JavaMath.cpp
    Editor/Scripting/GameScriptTypes.cpp
    Editor/Map/MapDungeonDialog.cpp
    Editor/Map/SaveMapPresetDialog.cpp
    Editor/Map/MapPresetStore.cpp
    Editor/Map/MapPresetPreview.cpp
    Editor/Map/MapPropertiesDialog.cpp
    Editor/Project/Git/GitController.cpp
    Editor/Project/Git/GitGraph.cpp
    Editor/Project/Git/GitHistoryView.cpp
    Editor/Project/Git/GitModel.cpp
    Editor/Project/Git/GitPatch.cpp
    Editor/Project/Git/GitDialog.cpp
    Editor/Project/Git/GitRepository.cpp
    Editor/Project/Git/GitProcess.cpp
    Editor/Map/MapSampleDialog.cpp
    Editor/Map/MergeMapsDialog.cpp
    Editor/Map/SplitMapDialog.cpp
    Editor/Map/MapSplit.cpp
    Editor/Map/MapShiftDialog.cpp
    Editor/Map/MapTreeDocument.cpp
    Editor/Map/MapOperations.cpp
    Editor/Map/ReferenceSearchSource.cpp
    Editor/Map/ReferenceSearchDialog.cpp
    Editor/Map/MapAssembly.cpp
    Editor/Map/MapEventLinks.cpp
    Editor/Map/RegionEditor.cpp
    Editor/Map/RegionTools.cpp
    Editor/Map/RegionOverlay.cpp
    Editor/Map/RegionPolygon.cpp
    Editor/App/SteamResolver.cpp
    Editor/Project/NewProjectDialog.cpp
    Editor/Project/MigrationDialog.cpp
    Editor/Logging/Log.cpp
    Editor/App/NoticeDialog.cpp
    Editor/App/ProjectWorkspace.cpp
    Editor/Project/ErrorCheckingDialog.cpp
    Editor/Project/PluginPreview.cpp
    Editor/Project/ResourceManager.cpp
    Editor/Map/RegionDefinitions.cpp
    Editor/Map/MapBrowser.cpp
    Editor/Map/MapZoomOverlay.cpp
    Editor/Project/MapState.cpp
    Editor/Project/ProjectFonts.cpp
    Editor/Project/ProjectMigration.cpp
    Editor/Map/EventPageExtras.cpp
    Editor/Map/Commands/CommandController.cpp
    Editor/Map/Commands/CommandDocument.cpp
    Editor/Map/Commands/EventCommands.cpp
    Editor/Map/Commands/EventLocale.cpp
    Editor/Map/EventTemplateSave.cpp
    Editor/Map/EventTemplateDialog.cpp
    Editor/Map/EventTemplatePlacement.cpp
    Editor/Map/EventLocaleDialog.cpp
    Editor/Map/Tilemap/MapTiles.cpp
    Editor/Map/Tilemap/MapTileset.cpp
    Editor/Map/Tilemap/TilePainter.cpp
    Editor/App/Managers/DownloadDialog.cpp
    Editor/App/Managers/DownloadView.cpp
    Editor/App/Managers/NWJSPlayTest.cpp
    Editor/App/Managers/NWJSVersionManager.cpp
    Editor/App/Managers/NWJSRuntime.cpp
    Editor/App/Managers/DownloadManager.cpp
    Editor/App/Managers/DownloadTransport.cpp
    Editor/App/Managers/ClipboardManager.cpp
    Editor/Map/Commands/CommandPicker.cpp
    Editor/Map/Commands/PluginCommandController.cpp
    Editor/Map/Commands/PluginCommandDialog.cpp
    Editor/Scripting/Preview/ScriptPreviewDialog.cpp
    Editor/Map/Commands/EventCommandDialog.cpp
    Editor/Map/Commands/EventFieldController.cpp
    Editor/Map/Commands/CharacterTargets.cpp
    Editor/Map/Commands/CommandReference.cpp
    Editor/Map/Commands/MessageInputForm.cpp
    Editor/Map/Commands/ConditionalForm.cpp
    Editor/Map/Commands/VariableOperandForm.cpp
    Editor/Map/Commands/ShowTextForm.cpp
    Editor/Map/Commands/MoveRouteController.cpp
    Editor/Map/Commands/MoveRouteDialog.cpp
    Editor/Picker/AudioPicker.cpp
    Editor/Picker/ImagePicker.cpp
    Editor/Picker/MediaDirectory.cpp
    Editor/Picker/ObjectPicker.cpp
    Editor/Project/Sound.cpp
    Editor/Graphics/CellAnimation.cpp
    Editor/Graphics/HueRotation.cpp)
target_include_directories(ore_project PUBLIC librpgm ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ore_project PUBLIC ore_filenames librpgm Glacier::UI spdlog::spdlog PRIVATE ore_script_types SDL3::SDL3 PNG::PNG SDL3_mixer::SDL3_mixer)
option(ORE_NWJS_DOWNLOADS "Allow verified NW.js downloads in the runtime manager" ON)
if(ORE_NWJS_DOWNLOADS)
  find_package(CURL 7.85 QUIET)
  find_package(LibArchive QUIET)
  find_package(OpenSSL QUIET COMPONENTS Crypto)
  if(TARGET CURL::libcurl AND TARGET LibArchive::LibArchive AND TARGET OpenSSL::Crypto)
    set(ore_download_libraries CURL::libcurl LibArchive::LibArchive OpenSSL::Crypto)
    set_source_files_properties(Editor/App/Managers/DownloadTransport.cpp PROPERTIES COMPILE_DEFINITIONS ORE_NWJS_DOWNLOADS=1)
    target_link_libraries(ore_project PRIVATE ${ore_download_libraries})
  else()
    message(STATUS "OpenRPGEditor: curl, libarchive or OpenSSL Crypto unavailable. NW.js Manager will use local runtimes only.")
  endif()
endif()

add_executable(OpenRPGEditor
    Editor/App/Main.cpp
    Editor/Project/WebExport.cpp
    Editor/Graphics/EffectPreview.cpp
    Editor/App/PackageController.cpp
    Editor/App/PackageDialog.cpp
    Editor/App/EditorTools.cpp
    Editor/Scripting/Plugins/PluginEditor.cpp
    Editor/Scripting/Plugins/ShaderPreview.cpp
    Editor/App/Settings/SettingsController.cpp
    Editor/App/Settings/SettingsDialog.cpp
    Editor/App/FirstBoot/FirstBootWizard.cpp
    Editor/Map/EventDialog.cpp
    Editor/Map/EventImageBox.cpp
    Editor/Database/ItemEditor.cpp
    Editor/Database/ActorEditor.cpp
    Editor/Database/DatabaseEditor.cpp
    Editor/Database/TilesetController.cpp
    Editor/Database/TilesetEditor.cpp)
glacier_add_resources(OpenRPGEditor assets/editor.grc)
file(GLOB model_catalogs CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/librpgm/i18n/po/*.po")
foreach(catalog IN LISTS model_catalogs)
  get_filename_component(locale "${catalog}" NAME_WE)
  glacier_add_translation(OpenRPGEditor "${catalog}" "librpgm.${locale}")
endforeach()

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

endif()
option(ORE_COMPILE_LAYOUTS "Build the generated C++ alongside editor layouts" OFF)
if(ORE_COMPILE_LAYOUTS)
  glacier_compile_project(OpenRPGEditor UPPER_CASE)
  target_compile_definitions(OpenRPGEditor PRIVATE ORE_COMPILE_LAYOUTS=1)
endif()
target_compile_definitions(OpenRPGEditor PRIVATE EDITOR_JSON)
target_link_libraries(OpenRPGEditor PRIVATE ore_project ore_map_workspace Glacier::UI Glacier::Designer glacier_example_assets)
set_target_properties(OpenRPGEditor PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")

add_subdirectory("${PROJECT_SOURCE_DIR}/extern/angelscript/angelscript/projects/cmake" "${PROJECT_BINARY_DIR}/angelscript")
add_subdirectory("${PROJECT_SOURCE_DIR}/extern/angelscript_addon_cmake" "${PROJECT_BINARY_DIR}/addons")
add_library(ore_script INTERFACE)
target_include_directories(ore_script INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ore_script INTERFACE angelscript_addons)

set(ore_core_script "${CMAKE_CURRENT_SOURCE_DIR}/assets/plugins/ore.core/src/main.as")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${ore_core_script}")
file(READ "${ore_core_script}" ore_core_source)
configure_file(Editor/Scripting/Plugins/CoreScript.hpp.in generated/CoreScript.hpp @ONLY)
set(ore_effects_script "${CMAKE_CURRENT_SOURCE_DIR}/assets/plugins/ore.effects/src/main.as")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${ore_effects_script}")
file(READ "${ore_effects_script}" ore_effects_source)
configure_file(Editor/Scripting/Plugins/EffectsScript.hpp.in generated/EffectsScript.hpp @ONLY)

add_library(ore_plugin_ui STATIC
    Editor/Scripting/Plugins/PluginTypes.cpp
    Editor/Scripting/Plugins/PluginUi.cpp Editor/Scripting/Plugins/PluginMapTools.cpp
    Editor/Scripting/Plugins/PluginFiles.cpp Editor/Scripting/Plugins/PluginImages.cpp)
add_library(OpenRPGEditor::PluginUi ALIAS ore_plugin_ui)
target_include_directories(ore_plugin_ui PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(ore_plugin_ui PUBLIC librpgm ore_script Glacier::UI PRIVATE ore_script_types PNG::PNG nlohmann_json::nlohmann_json)
target_link_libraries(ore_project PRIVATE ore_plugin_ui)
target_link_libraries(OpenRPGEditor PRIVATE ore_plugin_ui)

add_library(ore_dungeon_generator STATIC Editor/Map/DungeonGenerator.cpp)
target_link_libraries(ore_dungeon_generator PUBLIC ore_project ore_plugin_ui)

set(ore_manager_sources
    Editor/Scripting/Plugins/PluginProjectStore.cpp
    Editor/Scripting/Plugins/PluginChanges.cpp
    Editor/Scripting/Plugins/PluginManager.cpp
    Editor/Scripting/Plugins/PluginInfo.cpp
    Editor/Scripting/Plugins/PluginResolver.cpp)
target_sources(OpenRPGEditor PRIVATE ${ore_manager_sources})

add_library(ore_conversion STATIC
    Editor/Scripting/Import/Converter.cpp
    Editor/Scripting/Import/MarshalSource.cpp
    Editor/Scripting/Import/LcfSource.cpp)
target_link_libraries(ore_conversion PUBLIC ore_script nlohmann_json::nlohmann_json PRIVATE liblcf::liblcf pugixml::pugixml rubymarshal::rubymarshal)
add_executable(ore_normalize "${PROJECT_SOURCE_DIR}/tools/FilenameNormalizer/Main.cpp")
target_link_libraries(ore_normalize PRIVATE ore_filenames)
# The shared command line parser is header-only. Keep window and graphics
# libraries out of the offline tool.
target_include_directories(ore_normalize PRIVATE "$<TARGET_PROPERTY:Glacier::UI,INTERFACE_INCLUDE_DIRECTORIES>")
set_target_properties(ore_normalize PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
if(MINGW)
  target_link_options(ore_normalize PRIVATE -municode)
endif()

add_executable(ore_convert Editor/Scripting/Import/Main.cpp)
target_link_libraries(ore_convert PRIVATE ore_conversion)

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

add_executable(ore_asbuild Editor/Scripting/Tools/AsBuild.cpp)
set_target_properties(ore_asbuild PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
target_link_libraries(ore_asbuild PRIVATE librpgm ore_plugin_ui)

set(editor_targets ore_dungeon_generator ore_normalize ore_filenames ore_animation_actions ore_script_preview ore_script_types ore_asbuild ore_game_debug ore_conversion ore_convert rubymarshal ore_plugin_ui librpgm ore_project OpenRPGEditor)
if(TARGET Effekseer)

    if(TARGET EffekseerRendererCommon)

        target_link_libraries(OpenRPGEditor PRIVATE EffekseerRendererCommon)
        target_compile_definitions(OpenRPGEditor PRIVATE ORE_EFFECT_SPRITES=1)

    endif()
    if(ORE_EFFEKSEER_GL AND TARGET EffekseerRendererGL)
        target_link_libraries(OpenRPGEditor PRIVATE EffekseerRendererGL OpenGL::GL)
        target_compile_definitions(OpenRPGEditor PRIVATE ORE_EFFECT_PREVIEW=1)

    elseif(NOT TARGET EffekseerRendererCommon)
        message(STATUS "OpenRPGEditor: MZ runtime only. Effect previews require EffekseerRendererCommon or EffekseerRendererGL.")
    endif()

endif()

if(ORE_COMPILE_LAYOUTS)
  file(GLOB_RECURSE form_sources CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" Editor/*.ui.cpp)
  add_library(ore_forms STATIC ${form_sources})
  target_link_libraries(ore_forms PUBLIC Glacier::UI)
  target_link_libraries(ore_project PRIVATE ore_forms)
  target_compile_definitions(ore_project PRIVATE ORE_COMPILE_LAYOUTS=1)
  if(ORE_LIVE_LAYOUTS AND GLACIER_DEV_LAYOUTS)
    include("${PROJECT_SOURCE_DIR}/cmake/FormSymbol.cmake")
    set(declarations "")
    set(entries "")
    foreach(form IN LISTS form_sources)
      get_filename_component(name "${form}" NAME_WE)
      get_filename_component(directory "${form}" DIRECTORY)
      ore_form_symbol(symbol "${name}")
      string(APPEND declarations "#include \"${directory}/${name}.ui.hpp\"\n")
      string(APPEND entries "  if (name == \"${name}\") return glacier::generated::${symbol}.toJson();\n")
    endforeach()
    file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/LiveFormSources.hpp"
      CONTENT "${declarations}static std::string compiledForm(std::string_view name) {\n${entries}  return {};\n}\n")
    target_include_directories(ore_project PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")

  endif()
  list(APPEND editor_targets ore_forms)
  target_link_libraries(OpenRPGEditor PRIVATE ore_forms)

endif()

add_library(ore_lcf_import STATIC
    Editor/Project/Import/LcfImport.cpp
    Editor/Project/Import/LcfImportDialog.cpp
    Editor/Project/Import/LcfProject.cpp)
target_link_libraries(ore_lcf_import PUBLIC ore_project PRIVATE ore_conversion)
if(ORE_COMPILE_LAYOUTS)
  target_link_libraries(ore_lcf_import PRIVATE ore_forms)
  target_compile_definitions(ore_lcf_import PRIVATE ORE_COMPILE_LAYOUTS=1)
endif()
if(ORE_LIVE_LAYOUTS AND GLACIER_DEV_LAYOUTS)
  target_compile_definitions(ore_lcf_import PRIVATE $<$<CONFIG:Debug>:ORE_LIVE_LAYOUTS=1>)
endif()
target_link_libraries(OpenRPGEditor PRIVATE ore_lcf_import)
list(APPEND editor_targets ore_lcf_import)

add_library(ore_map_workspace STATIC Editor/Map/MapWorkspace.cpp Editor/Map/TilesetUsage.cpp)
target_link_libraries(ore_map_workspace PUBLIC ore_dungeon_generator)
if(ORE_COMPILE_LAYOUTS)
  target_link_libraries(ore_map_workspace PRIVATE ore_forms)
  target_compile_definitions(ore_map_workspace PRIVATE ORE_COMPILE_LAYOUTS=1)
endif()
if(ORE_LIVE_LAYOUTS)
  target_compile_definitions(ore_map_workspace PRIVATE $<$<CONFIG:Debug>:ORE_LIVE_LAYOUTS=1>)
endif()
list(APPEND editor_targets ore_map_workspace)

add_library(ore_animation_actions STATIC
    Editor/Database/AnimationActions.cpp
    Editor/Database/AnimationSampling.cpp)
target_include_directories(ore_animation_actions PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(ore_animation_actions PUBLIC nlohmann_json::nlohmann_json PRIVATE Glacier::UI librpgm)

add_library(ore_database STATIC
    Editor/Database/BattleTest.cpp
    Editor/Database/DatabasePages.cpp
    Editor/Database/AnimationEditor.cpp
    Editor/Graphics/AnimationPreview.cpp
    Editor/Database/DatabasePageEditor.cpp
    Editor/Database/EffectList.cpp
    Editor/Database/ClassEditor.cpp
    Editor/Database/RecordEditor.cpp
    Editor/Database/CommonEventPlayback.cpp
    Editor/Database/CommonEventPreview.cpp
    Editor/Database/IconPicker.cpp
    Editor/Database/RecordPickers.cpp
    Editor/Database/MappingEditor.cpp
    Editor/Database/TemplateEditor.cpp
    Editor/Database/TroopController.cpp
    Editor/Database/TroopEditor.cpp
    Editor/Database/TroopLayout.cpp
    Editor/Database/GameConstants.cpp
    Editor/Database/LocaleCatalog.cpp
    Editor/Database/ProjectTexts.cpp
    Editor/Database/SystemRecords.cpp
    Editor/Database/AnimationDetails.cpp
    Editor/Database/AnimationFields.cpp
    Editor/Database/AnimationTracks.cpp
    Editor/Database/AnimationVisibility.cpp
    Editor/Database/AnimationTimeline.cpp
    Editor/Graphics/AnimationAudio.cpp)
target_link_libraries(ore_database PUBLIC ore_project PRIVATE ore_animation_actions SDL3::SDL3)
if(TARGET Effekseer AND TARGET EffekseerRendererCommon)
    target_sources(ore_database PRIVATE Editor/Graphics/EffectSpriteRenderer.cpp)
    target_link_libraries(ore_database PRIVATE EffekseerRendererCommon Effekseer)
    target_compile_definitions(ore_database PRIVATE ORE_EFFECT_SPRITES=1)
endif()
target_link_libraries(OpenRPGEditor PRIVATE ore_database)
if(ORE_COMPILE_LAYOUTS)
  target_link_libraries(ore_database PRIVATE ore_forms)
  target_compile_definitions(ore_database PRIVATE ORE_COMPILE_LAYOUTS=1)
endif()
if(ORE_LIVE_LAYOUTS)
  target_compile_definitions(ore_database PRIVATE $<$<CONFIG:Debug>:ORE_LIVE_LAYOUTS=1>)
endif()
list(APPEND editor_targets ore_database)

add_library(ore_script_preview STATIC Editor/Scripting/Preview/ScriptPreview.cpp)
target_include_directories(ore_script_preview PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(ore_script_preview PRIVATE ore_quickjs PUBLIC nlohmann_json::nlohmann_json)
target_link_libraries(ore_game_debug PRIVATE ore_script_preview)

if(ORE_COMPILE_LAYOUTS)
  target_link_libraries(ore_game_debug PRIVATE ore_forms)
  target_compile_definitions(ore_game_debug PRIVATE ORE_COMPILE_LAYOUTS=1)

endif()

add_library(ore_pixi STATIC Editor/Scripting/Plugins/PIXIDraw.cpp)
target_sources(ore_pixi PRIVATE Editor/Scripting/Plugins/PIXIShim.cpp Editor/Scripting/Plugins/ShaderImage.cpp)
target_include_directories(ore_pixi PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(ore_pixi PUBLIC Glacier::UI nlohmann_json::nlohmann_json)
target_link_libraries(ore_project PRIVATE ore_script_preview ore_pixi)
target_link_libraries(ore_plugin_ui PRIVATE ore_pixi)
target_link_libraries(OpenRPGEditor PRIVATE ore_pixi)
list(APPEND editor_targets ore_pixi)

include("${PROJECT_SOURCE_DIR}/tests/CMakeLists.txt")

foreach(target IN LISTS editor_targets)
    target_compile_definitions(${target} PRIVATE JSON_NOEXCEPTION SPDLOG_NO_EXCEPTIONS FMT_EXCEPTIONS=0)
    if(MSVC)
        target_compile_options(${target} PRIVATE /EHs-c-)
    else()
        target_compile_options(${target} PRIVATE -fno-exceptions)
    endif()
endforeach()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  include(GNUInstallDirs)
  set(ORE_EXECUTABLE OpenRPGEditor)
  configure_file(Manifests/App.desktop.in OpenRPGEditor.desktop @ONLY)
  install(TARGETS OpenRPGEditor ore_normalize RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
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
