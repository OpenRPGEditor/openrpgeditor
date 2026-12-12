#include "Editor/Scripting/Plugins/ScriptDebuggerDialog.hpp"

#include "Editor/Scripting/Plugins/EditorPluginManager.hpp"

#include "orei18n.hpp"

ScriptDebuggerDialog::ScriptDebuggerDialog()
: ITypedDialogController(130, 32) {
  dialogLayout().setHasCancelButton(false);
  setStaysOpenWhenDocked(true);
}

void ScriptDebuggerDialog::showLocation(const ScriptLocation& location) {
  if (ScriptDebugger* debugger = EditorPluginManager::instance().debugger()) {
    debugger->showLocation(location);
    setOpen(true);
  }
}

std::tuple<bool, bool> ScriptDebuggerDialog::draw() {
  ScriptDebugger* debugger = EditorPluginManager::instance().debugger();
  if (!debugger || !EditorPluginManager::developerMode()) {
    m_open = false;
  }
  if (beginDialog(trNOOP("Debugger"))) {
    debugger->drawContents();
    endDialog();
  }
  return {!m_open, m_confirmed};
}
