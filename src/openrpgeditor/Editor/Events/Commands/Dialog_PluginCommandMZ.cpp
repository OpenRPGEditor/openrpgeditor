#include "Editor/Events/Commands/Dialog_PluginCommandMZ.hpp"

#include "Database/Database.hpp"
#include "Editor/Scripting/Plugins/EditorPluginManager.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include "orei18n.hpp"

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <format>
#include <sstream>

namespace {
// The name of a database entry, for the types that pick one by ID
std::optional<std::string> databaseName(const std::string& type, const int id) {
  const Database* db = Database::instance();
  if (!db) {
    return std::nullopt;
  }
  if (type == "actor")
    return db->actorNameAndId(id);
  if (type == "class")
    return db->classNameAndId(id);
  if (type == "skill")
    return db->skillNameAndId(id);
  if (type == "item")
    return db->itemNameAndId(id);
  if (type == "weapon")
    return db->weaponNameAndId(id);
  if (type == "armor")
    return db->armorNameAndId(id);
  if (type == "enemy")
    return db->enemyNameAndId(id);
  if (type == "troop")
    return db->troopNameAndId(id);
  if (type == "state")
    return db->stateNameAndId(id);
  if (type == "animation")
    return db->animationNameAndId(id);
  if (type == "tileset")
    return db->tilesetNameAndId(id);
  if (type == "common_event")
    return db->commonEventNameAndId(id);
  if (type == "switch")
    return db->switchNameAndId(id);
  if (type == "variable")
    return db->variableNameAndId(id);
  return std::nullopt;
}

bool isDatabaseType(const std::string& type) {
  static constexpr std::array types{"actor", "class", "skill", "item", "weapon", "armor", "enemy", "troop", "state", "animation", "tileset", "common_event", "switch", "variable"};
  return std::ranges::find(types, type) != types.end();
}

int toInt(const std::string& text) {
  int value = 0;
  std::from_chars(text.data(), text.data() + text.size(), value);
  return value;
}

double toDouble(const std::string& text) {
  double value = 0.0;
  std::from_chars(text.data(), text.data() + text.size(), value);
  return value;
}

std::string numberText(const double value, const int decimals) { return decimals > 0 ? std::format("{:.{}f}", value, decimals) : std::to_string(static_cast<long long>(std::llround(value))); }
} // namespace

Dialog_PluginCommandMZ::Dialog_PluginCommandMZ(const std::string& name, const std::shared_ptr<PluginCommandMZ>& cmd)
: EventCommandDialog(name, cmd, "PluginCommandMZ", 60, 24)
, m_edit(*m_command) {}

const PluginHeader* Dialog_PluginCommandMZ::header(const std::string& plugin) {
  auto it = m_headers.find(plugin);
  if (it == m_headers.end()) {
    const Database* db = Database::instance();
    std::optional<PluginHeader> loaded;
    if (db && !plugin.empty()) {
      loaded = PluginHeader::load(db->basePath / "js" / "plugins" / (plugin + ".js"), db->system ? db->system->locale() : std::string{});
    }
    it = m_headers.emplace(plugin, std::move(loaded)).first;
  }
  return it->second ? &*it->second : nullptr;
}

void Dialog_PluginCommandMZ::resetArguments(const PluginHeaderCommand* command) {
  m_edit.arguments = nlohmann::ordered_json::object();
  if (!command) {
    return;
  }
  for (const PluginHeaderParameter& argument : command->arguments) {
    m_edit.arguments[argument.name] = argument.defaultValue;
  }
}

void Dialog_PluginCommandMZ::drawContents() {
  const Database* db = Database::instance();
  // The project's plugins that declare commands, and the command's own plugin even if it's gone
  std::vector<std::string> plugins;
  if (db && db->plugins) {
    for (const Plugin& plugin : db->plugins->plugins) {
      if (const PluginHeader* found = header(plugin.name); found && !found->commands.empty()) {
        plugins.push_back(plugin.name);
      }
    }
  }
  if (!m_edit.pluginName.empty() && std::ranges::find(plugins, m_edit.pluginName) == plugins.end()) {
    plugins.push_back(m_edit.pluginName);
  }

  const PluginHeader* pluginHeader = header(m_edit.pluginName);
  {
    ImGui::HBoxLayout row("##plugin_command_mz_selection", {-1, 0});
    row.addWidget(1.f);
    GroupBox pluginGroup(trNOOP("Plugin Name"), "##plugin_command_mz_plugin", {-1, 0});
    if (pluginGroup.begin()) {
      ImGui::SetNextItemWidth(-1);
      if (ImGui::BeginCombo("##plugin_command_mz_plugin_combo", m_edit.pluginName.c_str())) {
        for (const std::string& plugin : plugins) {
          if (ImGui::Selectable(plugin.c_str(), plugin == m_edit.pluginName) && plugin != m_edit.pluginName) {
            m_edit.pluginName = plugin;
            pluginHeader = header(plugin);
            // A new plugin starts at its first command
            const PluginHeaderCommand* first = pluginHeader && !pluginHeader->commands.empty() ? &pluginHeader->commands.front() : nullptr;
            m_edit.commandName = first ? first->name : std::string{};
            resetArguments(first);
          }
        }
        ImGui::EndCombo();
      }
    }
    pluginGroup.end();

    row.addWidget(1.f);
    GroupBox commandGroup(trNOOP("Command Name"), "##plugin_command_mz_command", {-1, 0});
    if (commandGroup.begin()) {
      const PluginHeaderCommand* current = pluginHeader ? pluginHeader->command(m_edit.commandName) : nullptr;
      ImGui::SetNextItemWidth(-1);
      if (ImGui::BeginCombo("##plugin_command_mz_command_combo", current ? current->displayName().c_str() : m_edit.commandName.c_str())) {
        if (pluginHeader) {
          for (const PluginHeaderCommand& command : pluginHeader->commands) {
            if (ImGui::Selectable(std::format("{}##{}", command.displayName(), command.name).c_str(), command.name == m_edit.commandName) && command.name != m_edit.commandName) {
              m_edit.commandName = command.name;
              resetArguments(&command);
            }
            if (!command.description.empty()) {
              ImGui::SetItemTooltip("%s", command.description.c_str());
            }
          }
        }
        ImGui::EndCombo();
      }
    }
    commandGroup.end();
  }

  const PluginHeaderCommand* command = pluginHeader ? pluginHeader->command(m_edit.commandName) : nullptr;
  if (command && !command->description.empty()) {
    ImGui::TextWrapped("%s", command->description.c_str());
  }

  GroupBox arguments(trNOOP("Arguments"), "##plugin_command_mz_arguments", {-1, 0});
  if (arguments.begin()) {
    ImGui::BeginChild("##plugin_command_mz_arguments_scroll", {-1, ImGui::GetTextLineHeightWithSpacing() * 14});
#if !ORE_DISABLE_SCRIPTING
    const ScriptPluginCommandEditor* scripted = EditorPluginManager::instance().pluginCommandEditor(m_edit.pluginName, m_edit.commandName);
#else
    const ScriptPluginCommandEditor* scripted = nullptr;
#endif
    if (scripted) {
      scripted->edit(m_edit);
    } else if (!command) {
      ImGui::TextDisabled("%s", m_edit.pluginName.empty() ? trNOOP("Choose a plugin.")
                                : !pluginHeader           ? trNOOP("The plugin's file can't be read; its arguments are kept as they are.")
                                                          : trNOOP("The plugin doesn't declare this command; its arguments are kept as they are."));
    } else if (command->arguments.empty()) {
      ImGui::TextDisabled("%s", trNOOP("This command has no arguments."));
    } else {
      ImGui::FormLayout form("##plugin_command_mz_arguments_form");
      for (const PluginHeaderParameter& argument : command->arguments) {
        ImGui::PushID(argument.name.c_str());
        form.addRow(argument.displayName().c_str());
        drawArgument(argument);
        if (!argument.description.empty()) {
          ImGui::SetItemTooltip("%s", argument.description.c_str());
        }
        ImGui::PopID();
      }
    }
    ImGui::EndChild();
  }
  arguments.end();
}

void Dialog_PluginCommandMZ::drawArgument(const PluginHeaderParameter& argument) {
  std::string value = m_edit.argument(argument.name);
  const std::string type = argument.baseType();
  bool changed = false;

  if (argument.isList() || !argument.structName().empty()) {
    // Lists and structs are JSON text, as the game parses them
    const bool valid = value.empty() || nlohmann::json::accept(value);
    if (!valid) {
      ImGui::PushStyleColor(ImGuiCol_Text, ImVec4{0.95f, 0.45f, 0.42f, 1.f});
    }
    changed = ImGui::InputTextMultiline("##value", &value, {-1, ImGui::GetTextLineHeight() * 3 + ImGui::GetStyle().FramePadding.y * 2});
    if (!valid) {
      ImGui::PopStyleColor();
    }
  } else if (type == "multiline_string" || type == "note") {
    changed = ImGui::InputTextMultiline("##value", &value, {-1, ImGui::GetTextLineHeight() * 3 + ImGui::GetStyle().FramePadding.y * 2});
  } else if (type == "number") {
    double number = toDouble(value);
    const double step = argument.decimals > 0 ? std::pow(10.0, -argument.decimals) : 1.0;
    if (ImGui::InputDouble("##value", &number, step, step * 10, std::format("%.{}f", argument.decimals).c_str())) {
      number = std::clamp(number, argument.min.value_or(-9007199254740991.0), argument.max.value_or(9007199254740991.0));
      value = numberText(number, argument.decimals);
      changed = true;
    }
  } else if (type == "boolean") {
    const bool on = value == "true";
    if (ImGui::RadioButton(argument.on.c_str(), on)) {
      value = "true";
      changed = true;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton(argument.off.c_str(), !on)) {
      value = "false";
      changed = true;
    }
  } else if (type == "select") {
    const auto current = std::ranges::find_if(argument.options, [&](const auto& option) { return option.second == value; });
    if (ImGui::BeginCombo("##value", current != argument.options.end() ? current->first.c_str() : value.c_str())) {
      for (const auto& [label, optionValue] : argument.options) {
        if (ImGui::Selectable(label.c_str(), optionValue == value)) {
          value = optionValue;
          changed = true;
        }
      }
      ImGui::EndCombo();
    }
  } else if (type == "combo") {
    // Any text, with the options to pick from
    const float arrow = ImGui::GetFrameHeight();
    ImGui::SetNextItemWidth(ImGui::CalcItemWidth() - arrow - ImGui::GetStyle().ItemInnerSpacing.x);
    changed = ImGui::InputText("##value", &value);
    ImGui::SameLine(0, ImGui::GetStyle().ItemInnerSpacing.x);
    if (ImGui::BeginCombo("##options", nullptr, ImGuiComboFlags_NoPreview | ImGuiComboFlags_PopupAlignLeft)) {
      for (const auto& [label, optionValue] : argument.options) {
        if (ImGui::Selectable(label.c_str(), optionValue == value)) {
          value = optionValue;
          changed = true;
        }
      }
      ImGui::EndCombo();
    }
  } else if (isDatabaseType(type)) {
    int id = toInt(value);
    const float width = ImGui::CalcItemWidth();
    ImGui::SetNextItemWidth(std::min(width, ImGui::GetFontSize() * 8));
    if (ImGui::SpinInt("##value", &id)) {
      value = std::to_string(std::max(id, 0));
      changed = true;
    }
    ImGui::SameLine();
    ImGui::TextDisabled("%s", databaseName(type, id).value_or("").c_str());
  } else {
    // string, file and the types without a field of their own
    changed = ImGui::InputTextWithHint("##value", type == "file" && !argument.dir.empty() ? argument.dir.c_str() : "", &value);
  }

  if (changed) {
    m_edit.setArgument(argument.name, value);
  }
}

std::vector<std::string> Dialog_PluginCommandMZ::lines(const PluginHeaderCommand* command) {
#if !ORE_DISABLE_SCRIPTING
  if (const ScriptPluginCommandEditor* scripted = EditorPluginManager::instance().pluginCommandEditor(m_edit.pluginName, m_edit.commandName)) {
    std::vector<std::string> result;
    std::istringstream summary(scripted->summary(m_edit));
    for (std::string line; std::getline(summary, line);) {
      result.push_back(line);
    }
    return result;
  }
#endif
  // As MZ shows them: "Text = value" for each argument, in the header's order
  std::vector<std::string> result;
  if (command) {
    for (const PluginHeaderParameter& argument : command->arguments) {
      result.push_back(std::format("{} = {}", argument.displayName(), m_edit.argument(argument.name)));
    }
  } else {
    for (const auto& [name, value] : m_edit.arguments.items()) {
      result.push_back(std::format("{} = {}", name, value.is_string() ? value.get<std::string>() : value.dump()));
    }
  }
  return result;
}

void Dialog_PluginCommandMZ::save() {
  const PluginHeader* pluginHeader = header(m_edit.pluginName);
  const PluginHeaderCommand* command = pluginHeader ? pluginHeader->command(m_edit.commandName) : nullptr;
  m_command->pluginName = m_edit.pluginName;
  m_command->commandName = m_edit.commandName;
  m_command->commandText = command ? command->displayName() : m_edit.commandText;
  m_command->arguments = m_edit.arguments;
  m_command->setLines(lines(command));
  m_command->setModified();
}
