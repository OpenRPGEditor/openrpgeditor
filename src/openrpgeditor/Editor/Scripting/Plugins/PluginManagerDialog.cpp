#include "Editor/Scripting/Plugins/PluginManagerDialog.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include "orei18n.hpp"

#include <angelscript.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <format>
#include <ranges>

namespace {
ImVec4 statusColor(const PluginStatus status) {
  switch (status) {
  case PluginStatus::Loaded:
    return {0.45f, 0.82f, 0.5f, 1.f};
  case PluginStatus::Disabled:
  case PluginStatus::NotNeeded:
  case PluginStatus::Ready:
    return ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
  default:
    return {0.95f, 0.45f, 0.42f, 1.f};
  }
}

float lines(const float count) { return ImGui::GetTextLineHeightWithSpacing() * count; }
} // namespace

PluginManagerDialog::PluginManagerDialog(EditorPluginManager& manager)
: ITypedDialogController(120, 30)
, m_manager(manager) {
  dialogLayout().setHasApplyButton(true);
  setStaysOpenWhenDocked(true);
}

std::tuple<bool, bool> PluginManagerDialog::draw() {
  if (beginDialog(trNOOP("Plugin Manager"))) {
    {
      ImGui::HBoxLayout header("##plugin_manager_header", {-1, 0});
      header.addWidget();
      if (ImGui::Button(trNOOP("Reload All"))) {
        m_manager.requestReload();
      }
      ImGui::SetItemTooltip("%s", trNOOP("Unload every plugin and load them again"));
      header.addWidget(1.f);
      ImGui::TextDisabled("%s", m_manager.pluginsDirectory().generic_string().c_str());
      ImGui::SetItemTooltip("%s", trNOOP("Where your plugins are: each is a folder with a meta.json"));
    }
    {
      ImGui::HBoxLayout body("##plugin_manager_body", {-1, 0});
      body.addWidget();
      GroupBox list(trNOOP("Plugins"), "##plugin_manager_list", {ImGui::GetFontSize() * 26, 0});
      if (list.begin()) {
        drawList();
      }
      list.end();

      body.addWidget(1.f);
      GroupBox details(trNOOP("Plugin"), "##plugin_manager_details", {-1, 0});
      if (details.begin()) {
        ImGui::BeginChild("##plugin_manager_details_scroll", {-1, lines(24)});
        if (const auto it = std::ranges::find_if(m_manager.plugins(), [&](const Plugin& p) { return p.info.identifier == m_selected; }); it != m_manager.plugins().end()) {
          drawDetails(*it);
        } else {
          ImGui::TextDisabled("%s", trNOOP("Select a plugin to see its details"));
        }
        ImGui::EndChild();
      }
      details.end();
    }
    if (!m_saveError.empty()) {
      ImGui::TextColored(statusColor(PluginStatus::LoadError), "%s", m_saveError.c_str());
    }

    dialogLayout().setApplyEnabled(hasValidEdits());
    if (const auto button = endDialog(); button == DialogLayout::Button::Ok || button == DialogLayout::Button::Apply) {
      if (!save() && button == DialogLayout::Button::Ok) {
        // Kept open, to show what couldn't be written
        m_open = true;
      }
    } else if (button == DialogLayout::Button::Cancel) {
      m_edits.clear();
      m_saveError.clear();
    }
  }
  return {!m_open, m_confirmed};
}

void PluginManagerDialog::drawList() {
  // Loaded plugins in load order, then the rest by identifier
  std::vector<const Plugin*> rows;
  for (const Plugin& plugin : m_manager.plugins()) {
    rows.push_back(&plugin);
  }
  std::ranges::stable_sort(rows, [](const Plugin* a, const Plugin* b) {
    const int aIndex = a->status == PluginStatus::Loaded ? a->loadIndex : INT_MAX;
    const int bIndex = b->status == PluginStatus::Loaded ? b->loadIndex : INT_MAX;
    return aIndex != bIndex ? aIndex < bIndex : a->info.identifier < b->info.identifier;
  });

  constexpr ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_BordersOuter | ImGuiTableFlags_ScrollY;
  if (!ImGui::BeginTable("##plugin_manager_plugins", 4, flags, {-1, lines(24)})) {
    return;
  }
  ImGui::TableSetupScrollFreeze(0, 1);
  ImGui::TableSetupColumn("##enabled", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
  ImGui::TableSetupColumn(trNOOP("Name"), ImGuiTableColumnFlags_WidthStretch);
  ImGui::TableSetupColumn(trNOOP("Version"), ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("00.00.00").x);
  ImGui::TableSetupColumn(trNOOP("Status"), ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("Missing dependency").x);
  ImGui::TableHeadersRow();
  for (const Plugin* plugin : rows) {
    ImGui::PushID(plugin->directory.generic_string().c_str());
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    bool enabled = plugin->enabled;
    ImGui::BeginDisabled(plugin->builtIn || !plugin->manifestError.empty());
    if (ImGui::Checkbox("##enabled", &enabled)) {
      m_manager.setEnabled(plugin->info.identifier, enabled);
    }
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("%s", plugin->builtIn ? trNOOP("Part of the editor, always enabled") : trNOOP("Enable or disable the plugin"));
    ImGui::TableNextColumn();
    const std::string name = m_edits.contains(plugin->info.identifier) ? std::format("{}*", plugin->info.name) : plugin->info.name;
    if (ImGui::Selectable(name.c_str(), m_selected == plugin->info.identifier, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap)) {
      m_selected = plugin->info.identifier;
    }
    ImGui::SetItemTooltip("%s%s", plugin->info.identifier.c_str(), plugin->info.type == PluginInfo::Type::Library ? ", a library" : "");
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(plugin->info.version.toString().c_str());
    ImGui::TableNextColumn();
    ImGui::TextColored(statusColor(plugin->status), "%s", toString(plugin->status));
    if (!plugin->detail.empty()) {
      ImGui::SetItemTooltip("%s", plugin->detail.c_str());
    }
    ImGui::PopID();
  }
  ImGui::EndTable();
}

void PluginManagerDialog::drawDetails(const Plugin& plugin) {
  drawStatus(plugin);
  drawInformation(plugin);
  drawDependencies(plugin);
  drawProvides(plugin);
  drawFiles(plugin);
  if (EditorPluginManager::developerMode()) {
    drawDeveloper(plugin);
  }
}

void PluginManagerDialog::drawStatus(const Plugin& plugin) {
  GroupBox group(trNOOP("Status"), "##plugin_status", {-1, 0});
  if (group.begin()) {
    ImGui::TextColored(statusColor(plugin.status), "%s", toString(plugin.status));
    if (!plugin.detail.empty()) {
      ImGui::TextWrapped("%s", plugin.detail.c_str());
    }
    for (const std::string& note : plugin.notes) {
      ImGui::TextDisabled("%s", note.c_str());
    }
    if (!plugin.bytecodeNote.empty()) {
      ImGui::TextDisabled("%s", plugin.bytecodeNote.c_str());
    }
    ImGui::HBoxLayout buttons("##plugin_status_buttons");
    buttons.addWidget();
    if (ImGui::Button(trNOOP("Show in Log"))) {
      emit_signal(showInLog, plugin.info.identifier);
    }
    if (EditorPluginManager::developerMode() && !plugin.sections.empty()) {
      buttons.addWidget();
      if (ImGui::Button(trNOOP("Open in Debugger"))) {
        emit_signal(openInDebugger, ScriptLocation{plugin.sections.front(), 1, 0});
      }
    }
  }
  group.end();
}

void PluginManagerDialog::drawInformation(const Plugin& plugin) {
  GroupBox group(trNOOP("Information"), "##plugin_information", {-1, 0});
  if (!group.begin()) {
    group.end();
    return;
  }
  const PluginInfo& info = plugin.info;
  const bool editable = !plugin.builtIn && plugin.manifestError.empty();
  const auto editFor = [&]() -> Edit& {
    const auto [it, added] = m_edits.try_emplace(info.identifier);
    if (added) {
      it->second.info = info;
      it->second.version = info.version.toString();
    }
    return it->second;
  };
  Edit* edit = m_edits.contains(info.identifier) ? &m_edits[info.identifier] : nullptr;
  std::string name = edit ? edit->info.name : info.name;
  std::string author = edit ? edit->info.author : info.author;
  std::string email = edit ? edit->info.email : info.email;
  std::string license = edit ? edit->info.license : info.license;
  std::string version = edit ? edit->version : info.version.toString();
  std::string description = edit ? edit->info.description : info.description;

  {
    ImGui::FormLayout form("##plugin_information_form");
    ImGui::BeginDisabled(!editable);
    form.addRow(trNOOP("Name"));
    if (ImGui::InputText("##plugin_name", &name)) {
      editFor().info.name = name;
    }
    form.addRow(trNOOP("Author"));
    if (ImGui::InputText("##plugin_author", &author)) {
      editFor().info.author = author;
    }
    form.addRow(trNOOP("Email"));
    if (ImGui::InputText("##plugin_email", &email)) {
      editFor().info.email = email;
    }
    form.addRow(trNOOP("License"));
    if (ImGui::InputText("##plugin_license", &license)) {
      editFor().info.license = license;
    }
    form.addRow(trNOOP("Version"));
    const bool versionValid = Version::parse(version).has_value();
    if (!versionValid) {
      ImGui::PushStyleColor(ImGuiCol_Text, statusColor(PluginStatus::LoadError));
    }
    if (ImGui::InputText("##plugin_version", &version)) {
      Edit& changed = editFor();
      changed.version = version;
      if (const auto parsed = Version::parse(version)) {
        changed.info.version = *parsed;
      }
    }
    if (!versionValid) {
      ImGui::PopStyleColor();
    }
    ImGui::SetItemTooltip("%s", trNOOP("major.minor.patch, as in 1.2.0"));
    ImGui::EndDisabled();
    form.addRow(trNOOP("Identifier"));
    ImGui::TextUnformatted(info.identifier.c_str());
    form.addRow(trNOOP("Type"));
    ImGui::TextUnformatted(info.type == PluginInfo::Type::Library ? trNOOP("Library, for other plugins to use") : trNOOP("Plugin"));
    form.addRow(trNOOP("Folder"));
    ImGui::TextUnformatted(plugin.directory.generic_string().c_str());
    form.addRow(trNOOP("Created"));
    ImGui::TextUnformatted(info.dateCreated.c_str());
    form.addRow(trNOOP("Modified"));
    ImGui::TextUnformatted(info.lastModified.c_str());
  }
  ImGui::TextUnformatted(trNOOP("Description"));
  ImGui::BeginDisabled(!editable);
  if (ImGui::InputTextMultiline("##plugin_description", &description, {-1, lines(4)})) {
    editFor().info.description = description;
  }
  ImGui::EndDisabled();
  group.end();
}

void PluginManagerDialog::drawDependencies(const Plugin& plugin) {
  GroupBox group(trNOOP("Dependencies"), "##plugin_dependencies", {-1, 0});
  if (!group.begin()) {
    group.end();
    return;
  }
  std::vector<PluginDependency> dependencies = plugin.info.dependencies;
  // Every plugin links ore.core, whether it says so or not
  if (plugin.info.type == PluginInfo::Type::Plugin && std::ranges::none_of(dependencies, [](const PluginDependency& d) { return d.identifier == CoreLibraryIdentifier; })) {
    dependencies.insert(dependencies.begin(), {CoreLibraryIdentifier, *VersionRange::parse("*"), false});
  }
  if (dependencies.empty()) {
    ImGui::TextDisabled("%s", trNOOP("None"));
  } else if (ImGui::BeginTable("##plugin_dependencies_table", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_BordersOuter)) {
    ImGui::TableSetupColumn(trNOOP("Plugin"));
    ImGui::TableSetupColumn(trNOOP("Wants"));
    ImGui::TableSetupColumn(trNOOP("Installed"));
    ImGui::TableSetupColumn(trNOOP("Linked"));
    ImGui::TableHeadersRow();
    for (const PluginDependency& dependency : dependencies) {
      const Plugin* installed = m_manager.plugin(dependency.identifier);
      const bool linked = std::ranges::any_of(plugin.links, [&](const PluginLink& l) { return l.identifier == dependency.identifier; });
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::Text("%s%s", dependency.identifier.c_str(), dependency.optional ? trNOOP(" (optional)") : "");
      ImGui::TableNextColumn();
      ImGui::TextUnformatted(dependency.range.text().c_str());
      ImGui::TableNextColumn();
      if (installed) {
        ImGui::Text("%s%s", installed->info.version.toString().c_str(), installed->enabled ? "" : trNOOP(", disabled"));
      } else {
        ImGui::TextDisabled("%s", trNOOP("No"));
      }
      ImGui::TableNextColumn();
      if (linked) {
        ImGui::TextColored(statusColor(PluginStatus::Loaded), "%s", trNOOP("Yes"));
      } else {
        ImGui::TextColored(dependency.optional ? statusColor(PluginStatus::Disabled) : statusColor(PluginStatus::Blocked), "%s", trNOOP("No"));
      }
    }
    ImGui::EndTable();
  }

  std::string usedBy;
  for (const Plugin& other : m_manager.plugins()) {
    if (!isFailure(other.status) && std::ranges::any_of(other.links, [&](const PluginLink& l) { return l.identifier == plugin.info.identifier; })) {
      usedBy += (usedBy.empty() ? "" : ", ") + other.info.identifier;
    }
  }
  if (!usedBy.empty()) {
    ImGui::TextDisabled("%s %s", trNOOP("Used by:"), usedBy.c_str());
  }
  group.end();
}

void PluginManagerDialog::drawProvides(const Plugin& plugin) {
  if (!plugin.module || plugin.info.type != PluginInfo::Type::Library) {
    return;
  }
  GroupBox group(trNOOP("What It Gives the Plugins That Use It"), "##plugin_provides", {-1, 0});
  if (group.begin()) {
    const auto qualified = [](const asITypeInfo* type) { return std::format("{}{}{}", type->GetNamespace(), type->GetNamespace()[0] ? "::" : "", type->GetName()); };
    for (asUINT i = 0; i < plugin.module->GetObjectTypeCount(); ++i) {
      const asITypeInfo* type = plugin.module->GetObjectTypeByIndex(i);
      if ((type->GetFlags() & asOBJ_SHARED) && type->GetModule() == plugin.module) {
        ImGui::BulletText("class %s", qualified(type).c_str());
      }
    }
    for (asUINT i = 0; i < plugin.module->GetEnumCount(); ++i) {
      const asITypeInfo* type = plugin.module->GetEnumByIndex(i);
      if (type->GetFlags() & asOBJ_SHARED) {
        ImGui::BulletText("enum %s", qualified(type).c_str());
      }
    }
    for (asUINT i = 0; i < plugin.module->GetFunctionCount(); ++i) {
      const asIScriptFunction* function = plugin.module->GetFunctionByIndex(i);
      if (function->IsShared() || std::ranges::find(plugin.exports, function) != plugin.exports.end()) {
        ImGui::BulletText("%s", function->GetDeclaration(true, true, true));
      }
    }
  }
  group.end();
}

void PluginManagerDialog::drawFiles(const Plugin& plugin) {
  GroupBox group(trNOOP("Files"), "##plugin_files", {-1, 0});
  if (group.begin()) {
    std::vector<std::string> files;
    for (const auto& relative : plugin.info.files | std::views::values) {
      files.push_back(relative.generic_string());
    }
    std::ranges::sort(files);
    for (const std::string& file : files) {
      ImGui::TextUnformatted(file.c_str());
    }
    if (plugin.binaryOnly) {
      ImGui::TextDisabled("%s", trNOOP("It ships as bytecode only: it has no src/ folder, so it can't be rebuilt."));
    }
  }
  group.end();
}

void PluginManagerDialog::drawDeveloper(const Plugin& plugin) {
  GroupBox group(trNOOP("Plugin Development"), "##plugin_developer", {-1, 0});
  if (!group.begin()) {
    group.end();
    return;
  }
  if (!plugin.builtAgainst.empty()) {
    ImGui::TextWrapped("%s %s", trNOOP("Built against:"), plugin.builtAgainst.c_str());
  }
  if (plugin.module && !plugin.binaryOnly && !plugin.builtIn) {
    ImGui::SeparatorText(trNOOP("Ship as Bytecode Only"));
    {
      ImGui::HBoxLayout row("##plugin_export_row");
      row.addWidget();
      ImGui::Checkbox(trNOOP("Keep debug info"), &m_exportDebugInfo);
      ImGui::SetItemTooltip("%s", trNOOP("Line numbers and variable names, for the debugger and for errors. Without it the bytecode is smaller and holds less of the source."));
      row.addWidget();
      ImGui::Checkbox(trNOOP("Compress"), &m_exportCompressed);
      row.addWidget();
      if (ImGui::Button(trNOOP("Export Binary-Only Copy"))) {
        const auto folder = m_manager.exportBinaryOnly(plugin.info.identifier, m_exportDebugInfo, m_exportCompressed);
        m_lastExport = folder.empty() ? "" : folder.generic_string();
      }
    }
    if (!m_lastExport.empty() && m_lastExport.ends_with(plugin.directory.filename().generic_string())) {
      ImGui::TextWrapped(trNOOP("Exported to %s. Copy it into the plugins folder in place of the source copy to use it."), m_lastExport.c_str());
    }
  }
  if (!plugin.linkDeclarations.empty() && ImGui::TreeNode(trNOOP("Link declarations"))) {
    ImGui::TextDisabled("%s", trNOOP("Built in before its scripts:"));
    ImGui::TextUnformatted(plugin.linkDeclarations.c_str());
    ImGui::TreePop();
  }
  group.end();
}

bool PluginManagerDialog::hasValidEdits() const {
  return std::ranges::any_of(m_edits | std::views::values, [](const Edit& edit) { return Version::parse(edit.version).has_value(); });
}

bool PluginManagerDialog::save() {
  m_saveError.clear();
  for (auto it = m_edits.begin(); it != m_edits.end();) {
    if (!Version::parse(it->second.version)) {
      m_saveError = std::format("{}: {} {}", it->first, trNOOP("isn't a version:"), it->second.version);
      ++it;
      continue;
    }
    if (std::string error = m_manager.saveMetadata(it->first, it->second.info); !error.empty()) {
      m_saveError = std::move(error);
      ++it;
      continue;
    }
    it = m_edits.erase(it);
  }
  return m_saveError.empty();
}
