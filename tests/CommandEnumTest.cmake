cmake_minimum_required(VERSION 3.25)
cmake_path(GET CMAKE_CURRENT_LIST_DIR PARENT_PATH root)

# Command IDs belong to librpgm. Compare the enum in the editor and convert at the wire boundary.
file(GLOB sources "${root}/src/Editor/Map/Commands/*.cpp"
                  "${root}/src/Editor/Map/Commands/*.hpp")
if(NOT sources)
  message(FATAL_ERROR "No command sources found")
endif()

set(model "${root}/src/librpgm/Database")
list(APPEND sources "${model}/EventCommandDraft.cpp" "${model}/CommandParser.cpp")
foreach(source IN LISTS sources)
  file(STRINGS "${source}" violations REGEX "(^|[^a-zA-Z_])(case[ \t]+[0-9]+[ \t]*:|(m_)?code(\\(\\))?[ \t]*[!=]=[ \t]*[0-9]+)")
  if(violations)
    message(SEND_ERROR "Use librpgm enums in ${source}\n${violations}")
  endif()
endforeach()
