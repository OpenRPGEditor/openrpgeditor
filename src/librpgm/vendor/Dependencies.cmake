include(FetchContent)

function(rpgm_dependency name repository revision)
  if(TARGET ${name}::${name})
    return()
  endif()

  find_package(${name} CONFIG QUIET)
  if(TARGET ${name}::${name})
    return()
  endif()

  string(TOUPPER "${name}" key)
  set(local "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/${name}")
  if(NOT FETCHCONTENT_SOURCE_DIR_${key} AND EXISTS "${local}/CMakeLists.txt")
    set(FETCHCONTENT_SOURCE_DIR_${key} "${local}")
  endif()

  if(FETCHCONTENT_SOURCE_DIR_${key})
    message(STATUS "librpgm: using local ${name} fallback at ${FETCHCONTENT_SOURCE_DIR_${key}}")
  else()
    message(STATUS "librpgm: fetching ${repository} ${revision} as a fallback")
  endif()

  FetchContent_Declare(${name}
      GIT_REPOSITORY https://github.com/${repository}.git
      GIT_TAG ${revision}
      GIT_SUBMODULES "")
  FetchContent_MakeAvailable(${name})
endfunction()

set(JSON_BuildTests OFF)
set(MAGIC_ENUM_OPT_BUILD_EXAMPLES OFF)
set(MAGIC_ENUM_OPT_BUILD_TESTS OFF)
rpgm_dependency(nlohmann_json nlohmann/json v3.12.0)
rpgm_dependency(magic_enum Neargye/magic_enum v0.9.7)
find_package(Threads REQUIRED)
