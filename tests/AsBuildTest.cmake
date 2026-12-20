set(work "${CMAKE_CURRENT_BINARY_DIR}/asbuild-test")
file(MAKE_DIRECTORY "${work}/src")
set(input "${work}/src/plugin.as")
set(output "${work}/bin/plugin.plug")

# Neither compiler nor verifier may initialize globals or call the entry point.
file(WRITE "${input}" [=[
#include "nested/helper.as"
#include "nested/helper.as"
int neverRun() { while (true) {} return 0; }
int global = neverRun();
void buildUi() {
  ui::label("test", message());
  int cells = editor::width() * editor::height();
  ui::button("run", editor::mapName());
  ui::imageButton("image", "", "test.png");
  string bytes = plugin::readFile("settings");
  if (plugin::lastReadSucceeded()) ui::load(bytes);
  string map = project::readFile("data/Map001.json");
  if (project::lastReadSucceeded()) ui::label("map", map);
  ui::registerMvCommand("Move", "build", "apply");
  neverRun();
}
]=])
function(run expected)
  execute_process(COMMAND "${ASBUILD}" ${ARGN} RESULT_VARIABLE status ERROR_VARIABLE diagnostics TIMEOUT 10)
  if(NOT "${status}" STREQUAL "${expected}")
    message(FATAL_ERROR "Unexpected exit ${status} for ${ARGN}\n${diagnostics}")
  endif()
  set(messages "${diagnostics}" PARENT_SCOPE)
endfunction()

file(MAKE_DIRECTORY "${work}/src/nested")
file(WRITE "${work}/src/nested/helper.as" [=[
#include "value.as"
#ifdef ORE_EDITOR
string message() { return format("Test {}", value()); }
#endif
]=])
file(WRITE "${work}/src/nested/value.as" "int value() { return 42; }")
file(WRITE "${work}/outside.as" "void buildUi() {}")
file(WRITE "${work}/src/escape.as" [=[#include "../outside.as"]=])
run(1 --check "${work}/src/escape.as")
run(0 --check "${input}")
run(0 "${input}")
run(0 "${input}" "${work}/custom.plug")
file(SIZE "${output}" size)
if(size EQUAL 0)
  message(FATAL_ERROR "No bytecode written")
endif()
file(SHA256 "${input}" source)
file(SHA256 "${output}" compiled)
run(1 "${input}" "${input}")
file(SHA256 "${input}" after)
if(NOT source STREQUAL after)
  message(FATAL_ERROR "Input script changed")
endif()
file(WRITE "${input}" "void buildUi(){\n  ui::unknown();\n}\n")
run(1 "${input}" "${output}")
if(NOT messages MATCHES "plugin.as .2,")
  message(FATAL_ERROR "Missing source location in ${messages}")
endif()
file(SHA256 "${output}" after)
if(NOT compiled STREQUAL after)
  message(FATAL_ERROR "Failed build replaced existing bytecode")
endif()
file(WRITE "${input}" "void buildUi(){} void onUiEvent(int id){}")
run(1 --check "${input}")
file(WRITE "${input}" "void main(){}")
run(1 --check "${input}")
run(2)
