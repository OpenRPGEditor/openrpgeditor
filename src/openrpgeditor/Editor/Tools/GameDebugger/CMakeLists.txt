# Play-test game debugger: attaches to the NW.js DevTools port of a running
# play-test, injects ore_inspector.js and shows/edits the live game state.
# Development tooling only: nothing here is ever added to a deployed game.

# Embed ore_inspector.js as a byte array (avoids MSVC's string literal limit).
set(ORE_INSPECTOR_SCRIPT ${CMAKE_CURRENT_SOURCE_DIR}/ore_inspector.js)
set(ORE_INSPECTOR_HEADER ${CMAKE_CURRENT_BINARY_DIR}/generated/OreInspectorScript.hpp)
add_custom_command(
        OUTPUT ${ORE_INSPECTOR_HEADER}
        COMMAND ${CMAKE_COMMAND} -DINPUT=${ORE_INSPECTOR_SCRIPT} -DOUTPUT=${ORE_INSPECTOR_HEADER} -P ${CMAKE_CURRENT_SOURCE_DIR}/EmbedScript.cmake
        DEPENDS ${ORE_INSPECTOR_SCRIPT} ${CMAKE_CURRENT_SOURCE_DIR}/EmbedScript.cmake
        COMMENT "Embedding ore_inspector.js")

# Part of orecore: the debugger's UI is built from the editor's layouts, group boxes and dock layout
target_sources(
        orecore PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/WebSocketClient.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/WebSocketClient.hpp
        ${CMAKE_CURRENT_SOURCE_DIR}/GameInspector.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/GameInspector.hpp
        ${CMAKE_CURRENT_SOURCE_DIR}/DebuggerApp.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/DebuggerApp.hpp
)
# The generated header belongs to a target in this directory, orecore waits for it
add_custom_target(oregamedebugger_script DEPENDS ${ORE_INSPECTOR_HEADER})
add_dependencies(orecore oregamedebugger_script)
target_include_directories(orecore PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
