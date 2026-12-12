# cmake -DINPUT=ore_inspector.js -DOUTPUT=OreInspectorScript.hpp -P EmbedScript.cmake
file(READ ${INPUT} hex HEX)
string(LENGTH "${hex}" length)
math(EXPR size "${length} / 2")
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${hex}")
# Break the array into lines of 32 bytes.
string(REGEX REPLACE "((0x[0-9a-f][0-9a-f],){32})" "\\1\n  " bytes "${bytes}")
file(WRITE ${OUTPUT}
"#pragma once
// Generated from ore_inspector.js by EmbedScript.cmake. Do not edit.
#include <string_view>

namespace ws::detail {
inline constexpr unsigned char kOreInspectorScriptBytes[] = {
  ${bytes}
};
} // namespace ws::detail

namespace ws {
// The ore_inspector.js source, for GameInspector::Options::librarySource.
inline const std::string_view kOreInspectorScript{reinterpret_cast<const char*>(detail::kOreInspectorScriptBytes), ${size}};
} // namespace ws
")
