#pragma once

#include "Editor/Scripting/ScriptTypes.hpp"

class asIScriptEngine;

namespace ore::script {
// Capture declarations by value. No engine or host address survives the snapshot.
[[nodiscard]] ScriptTypes pluginTypes(const asIScriptEngine& engine, std::string_view core);
} // namespace ore::script
