#pragma once

#include "Editor/Dialogs/IDialogController.hpp"
#include "Editor/Scripting/Plugins/ScriptDebugger.hpp"

/**
 * The Debugger, in plugin developer mode: the loaded plugins' files, where breakpoints are set, and pausing. While a
 * script is paused the debugger takes over the window instead, see ScriptDebugger::drawPaused().
 *
 * It's dockable, and stays open while docked.
 */
class ScriptDebuggerDialog final : public ITypedDialogController<ScriptDebuggerDialog> {
public:
  ScriptDebuggerDialog();

  std::tuple<bool, bool> draw() override;

  // Opens the dialog at a place in a script, as clicking one in the Plugin Log does
  void showLocation(const ScriptLocation& location);
};
