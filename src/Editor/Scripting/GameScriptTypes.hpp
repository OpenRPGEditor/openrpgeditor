#pragma once

#include "glacier/widgets/input/ScriptEditor.hpp"
#include <cstdint>

namespace ore::script {
enum class GameScriptContext : std::uint8_t {
  Event,
  Movement,
};

// Only event script fields opt in. Text, filenames, JSON and plugin command
// arguments use the ordinary editor, even when they share the same control.
void configureGameScript(glacier::ScriptEditor& editor, bool mz, GameScriptContext context = GameScriptContext::Event);
} // namespace ore::script
