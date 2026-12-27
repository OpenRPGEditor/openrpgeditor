#include "Editor/Map/Commands/PluginCommandController.hpp"
#include "Editor/Scripting/Plugins/PluginUi.hpp"
#include "glacier/core/DiagnosticBag.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include <algorithm>
#include <string>

namespace editor {
bool PluginCommandController::open(const Json& command, const OpenEditor& openEditor, ore::script::PluginUi& panel) {
  if (!openEditor || !openEditor(command, panel)) {
    return false;
  }

  m_command = command;
  m_initialValues.clear();
  auto& view = panel.view();
  for (const auto* input : glacier::FocusChain(view).tabStops()) {
    const auto id = input->objectName();
    if (!id.empty()) {
      m_initialValues.emplace_back(std::string(id), view.value(id));
    }
  }

  return true;
}

bool PluginCommandController::modified(const ore::script::PluginUi& panel) const {
  return std::ranges::any_of(m_initialValues, [&](const auto& field) {
    return panel.view().value(field.first) != field.second;
  });
}

PluginCommandController::Result PluginCommandController::apply(ore::script::PluginUi& panel) {
  // PluginUi commits its draft only after the plugin accepts the arguments.
  if (panel.applyCommandEditor(m_command)) {
    return Result::Accepted;
  }

  return panel.diagnostics().hasErrors() ? Result::StandardEditor : Result::Invalid;
}
} // namespace editor
