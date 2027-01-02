function(rpgm_enum_tool target)
    add_executable(${target} ${ARGN})
    target_compile_features(${target} PRIVATE cxx_std_23)
    target_include_directories(${target} PRIVATE "${librpgm_SOURCE_DIR}")
    target_compile_definitions(${target} PRIVATE JSON_NOEXCEPTION)
    target_link_libraries(${target} PRIVATE nlohmann_json::nlohmann_json)
    if(MSVC)
        target_compile_options(${target} PRIVATE /utf-8 /EHs-c-)
    else()
        target_compile_options(${target} PRIVATE -fno-exceptions)
    endif()
endfunction()

rpgm_enum_tool(rpgm_enumgen "${CMAKE_CURRENT_SOURCE_DIR}/Main.cpp" "${librpgm_SOURCE_DIR}/Utils/AtomicFile.cpp")

set(database "${librpgm_SOURCE_DIR}/Database/Enums.json")
set(header "${librpgm_SOURCE_DIR}/Database/Enums.hpp")
add_custom_target(rpgm_generate_enums COMMAND rpgm_enumgen "${database}" "${header}" VERBATIM)

if(BUILD_TESTING OR NOT PROJECT_IS_TOP_LEVEL)
    set(fixture "${librpgm_SOURCE_DIR}/tests/RegistryNames.json")
    set(generated "${CMAKE_CURRENT_BINARY_DIR}/RegistryNames.hpp")
    add_custom_command(OUTPUT "${generated}"
        COMMAND rpgm_enumgen "${fixture}" "${generated}"
        DEPENDS rpgm_enumgen "${fixture}"
        VERBATIM)
    rpgm_enum_tool(rpgm_enum_registry_test
        "${generated}"
        "${librpgm_SOURCE_DIR}/tests/EnumRegistryTest.cpp"
        "${librpgm_SOURCE_DIR}/Utils/EnumRegistry.cpp"
        "${librpgm_SOURCE_DIR}/Database/Globals.cpp")
    target_include_directories(rpgm_enum_registry_test PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_link_libraries(rpgm_enum_registry_test PRIVATE magic_enum::magic_enum Threads::Threads)
    add_test(NAME rpgm_enum_registry COMMAND rpgm_enum_registry_test)
    add_test(NAME rpgm_enum_database COMMAND rpgm_enumgen --check "${database}" "${header}")
    add_test(NAME rpgm_enum_generation COMMAND "${CMAKE_COMMAND}" "-Dgenerator=$<TARGET_FILE:rpgm_enumgen>" -P "${CMAKE_CURRENT_SOURCE_DIR}/Test.cmake")
endif()
