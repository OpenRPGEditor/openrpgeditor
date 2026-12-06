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

add_library(
        oregamedebugger STATIC
        WebSocketClient.cpp
        WebSocketClient.hpp
        GameInspector.cpp
        GameInspector.hpp
        DebuggerApp.cpp
        DebuggerApp.hpp
        ${ORE_INSPECTOR_HEADER}
)
target_include_directories(
        oregamedebugger
        PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
        PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated
        ${CMAKE_CURRENT_SOURCE_DIR}/../.. # IconsFontAwesome6.h
)
target_compile_features(oregamedebugger PUBLIC cxx_std_23)
target_link_libraries(
        oregamedebugger
        PUBLIC imgui
        nlohmann_json::nlohmann_json
        PRIVATE libcurl
)
