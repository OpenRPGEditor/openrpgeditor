option(ORE_WITH_EFFEKSEER "Build MZ particle effect support" ON)
if(NOT ORE_WITH_EFFEKSEER)
    return()
endif()

find_package(Effekseer CONFIG QUIET)
if(TARGET Effekseer::Effekseer)
    add_library(Effekseer ALIAS Effekseer::Effekseer)
endif()
if(TARGET Effekseer)
    message(STATUS "OpenRPGEditor: using installed Effekseer")
    return()
endif()

# Populate without executing the upstream editor's root CMakeLists.
ore_dependency(Effekseer effekseer/Effekseer b5700082b49bc5f919610880dafddc90211a9a4e
    SOURCE_SUBDIR ore-runtime-only)
set(runtime "${Effekseer_SOURCE_DIR}")
# Build only the runtime. The upstream editor, graphics backends and network tools
# have their own dependencies and change the parent project's compiler settings.
include("${runtime}/cmake/FilterFolder.cmake")
function(WarnError target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /permissive-)
    else()
        target_compile_options(${target} PRIVATE -Werror=return-type)
    endif()
endfunction()

function(ore_add_effekseer)
    set(CMAKE_CXX_STANDARD 17)
    set(NETWORK_ENABLED OFF)
    set(EFK_THIRDPARTY_INCLUDES "${runtime}/Dev/Cpp/3rdParty/flatbuffers/include")
    add_subdirectory("${runtime}/Dev/Cpp/Effekseer" "${PROJECT_BINARY_DIR}/effekseer" EXCLUDE_FROM_ALL)
endfunction()
ore_add_effekseer()
unset(runtime)
