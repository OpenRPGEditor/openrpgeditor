#include "Editor/Scripting/Plugins/PluginLogDialog.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include "orei18n.hpp"

#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <format>
#include <set>

namespace {
ImVec4 levelColor(const PluginLog::Level level) {
  switch (level) {
  case PluginLog::Level::Info:
    return ImGui::GetStyleColorVec4(ImGuiCol_Text);
  case PluginLog::Level::Warning:
    return {0.95f, 0.78f, 0.35f, 1.f};
  case PluginLog::Level::Error:
    return {0.95f, 0.45f, 0.42f, 1.f};
  }
  return {};
}

const char* levelName(const PluginLog::Level level) {
  switch (level) {
  case PluginLog::Level::Info:
    return trNOOP("Info");
  case PluginLog::Level::Warning:
    return trNOOP("Warnings");
  case PluginLog::Level::Error:
    return trNOOP("Errors");
  }
  return "";
}

const char* sourceName(const PluginLog::Source source) {
  switch (source) {
  case PluginLog::Source::Compile:
    return trNOOP("Compiler");
  case PluginLog::Source::Resolve:
    return trNOOP("Loading");
  case PluginLog::Source::Runtime:
    return trNOOP("Runtime");
  case PluginLog::Source::Script:
    return trNOOP("Scripts");
  }
  return "";
}

bool containsCaseInsensitive(const std::string& text, const std::string& needle) {
  if (needle.empty()) {
    return true;
  }
  const auto lower = [](const unsigned char c) { return std::tolower(c); };
  return !std::ranges::search(text, needle, {}, lower, lower).empty();
}
} // namespace

PluginLogDialog::PluginLogDialog(PluginLog& log)
: ITypedDialogController(110, 22)
, m_log(log) {
  dialogLayout().setHasCancelButton(false);
  setStaysOpenWhenDocked(true);
}

void PluginLogDialog::showPlugin(const std::string& plugin) {
  m_pluginFilter = plugin;
  setOpen(true);
}

std::tuple<bool, bool> PluginLogDialog::draw() {
  const std::string title = std::format("{} ({} errors, {} warnings)", trNOOP("Plugin Log"), m_log.count(PluginLog::Level::Error), m_log.count(PluginLog::Level::Warning));
  if (beginDialog(title)) {
    drawFilters();
    drawEntries();

    ImGui::HBoxLayout& buttons = dialogLayout().beginButtonBox();
    buttons.addWidget();
    if (ImGui::Button(trNOOP("Clear"))) {
      m_log.clear();
    }
    buttons.addWidget();
    ImGui::Checkbox(trNOOP("Follow"), &m_follow);
    ImGui::SetItemTooltip("%s", trNOOP("Scroll to new entries as they're logged"));
    endDialog();
  }
  return {!m_open, m_confirmed};
}

void PluginLogDialog::drawFilters() {
  ImGui::HBoxLayout layout("##plugin_log_filters", {-1, 0});
  layout.addWidget();
  GroupBox levels(trNOOP("Show"), "##plugin_log_levels", {0, 0});
  if (levels.begin()) {
    ImGui::HBoxLayout row("##plugin_log_levels_row");
    for (int i = 0; i < 3; ++i) {
      row.addWidget();
      ImGui::PushStyleColor(ImGuiCol_Text, levelColor(static_cast<PluginLog::Level>(i)));
      ImGui::Checkbox(std::format("{}##level{}", levelName(static_cast<PluginLog::Level>(i)), i).c_str(), &m_showLevel[i]);
      ImGui::PopStyleColor();
    }
  }
  levels.end();

  layout.addWidget();
  GroupBox sources(trNOOP("From"), "##plugin_log_sources", {0, 0});
  if (sources.begin()) {
    ImGui::HBoxLayout row("##plugin_log_sources_row");
    for (int i = 0; i < 4; ++i) {
      row.addWidget();
      ImGui::Checkbox(std::format("{}##source{}", sourceName(static_cast<PluginLog::Source>(i)), i).c_str(), &m_showSource[i]);
    }
  }
  sources.end();

  layout.addWidget(1.f);
  GroupBox filter(trNOOP("Filter"), "##plugin_log_filter", {-1, 0});
  if (filter.begin()) {
    ImGui::HBoxLayout row("##plugin_log_filter_row", {-1, 0});
    std::set<std::string> plugins;
    for (const PluginLog::Entry& entry : m_log.entries()) {
      if (!entry.plugin.empty()) {
        plugins.insert(entry.plugin);
      }
    }
    if (!m_pluginFilter.empty()) {
      plugins.insert(m_pluginFilter);
    }
    row.addWidget();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
    if (ImGui::BeginCombo("##plugin_log_plugin", m_pluginFilter.empty() ? trNOOP("All plugins") : m_pluginFilter.c_str())) {
      if (ImGui::Selectable(trNOOP("All plugins"), m_pluginFilter.empty())) {
        m_pluginFilter.clear();
      }
      for (const std::string& plugin : plugins) {
        if (ImGui::Selectable(plugin.c_str(), plugin == m_pluginFilter)) {
          m_pluginFilter = plugin;
        }
      }
      ImGui::EndCombo();
    }
    row.addWidget(1.f);
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##plugin_log_search", trNOOP("Search messages"), &m_textFilter);
  }
  filter.end();
}

bool PluginLogDialog::shown(const PluginLog::Entry& entry) const {
  return m_showLevel[static_cast<int>(entry.level)] && m_showSource[static_cast<int>(entry.source)] && (m_pluginFilter.empty() || entry.plugin == m_pluginFilter) &&
         (containsCaseInsensitive(entry.message, m_textFilter) || containsCaseInsensitive(entry.plugin, m_textFilter));
}

void PluginLogDialog::drawLocation(const ScriptLocation& location) {
  if (!location.valid()) {
    return;
  }
  const std::string label = std::format("{}:{}", m_log.displayPath(location.section), location.line);
  if (!m_locationsClickable) {
    ImGui::TextDisabled("%s", label.c_str());
    return;
  }
  ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextLink));
  if (ImGui::Selectable(label.c_str(), false, ImGuiSelectableFlags_AllowOverlap)) {
    emit_signal(locationClicked, location);
  }
  ImGui::PopStyleColor();
  ImGui::SetItemTooltip("%s", trNOOP("Show in the debugger"));
}

void PluginLogDialog::drawEntries() {
  constexpr ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_BordersOuter | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY;
  const ImVec2 size{-1, ImGui::GetTextLineHeightWithSpacing() * 16};
  if (!ImGui::BeginTable("##plugin_log_entries", 5, flags, size)) {
    return;
  }
  ImGui::TableSetupScrollFreeze(0, 1);
  ImGui::TableSetupColumn(trNOOP("Time"), ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("00:00:00").x);
  ImGui::TableSetupColumn(trNOOP("From"), ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("Compiler").x);
  ImGui::TableSetupColumn(trNOOP("Plugin"), ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 8);
  ImGui::TableSetupColumn(trNOOP("Message"), ImGuiTableColumnFlags_WidthStretch);
  ImGui::TableSetupColumn(trNOOP("Where"), ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 11);
  ImGui::TableHeadersRow();

  for (const PluginLog::Entry& entry : m_log.entries()) {
    if (!shown(entry)) {
      continue;
    }
    ImGui::PushID(static_cast<int>(entry.id));
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TextDisabled("%s", entry.time.c_str());
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(sourceName(entry.source));
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(entry.plugin.empty() ? "-" : entry.plugin.c_str());
    ImGui::TableNextColumn();
    ImGui::PushStyleColor(ImGuiCol_Text, levelColor(entry.level));
    const std::string message = entry.repeats > 1 ? std::format("{} (x{})", entry.message, entry.repeats) : entry.message;
    if (entry.callStack.empty()) {
      ImGui::TextWrapped("%s", message.c_str());
      ImGui::PopStyleColor();
    } else {
      // Runtime errors open to their call stack
      const bool expanded = ImGui::TreeNodeEx("##entry", ImGuiTreeNodeFlags_SpanTextWidth, "%s", message.c_str());
      ImGui::PopStyleColor();
      if (expanded) {
        for (std::size_t i = 0; i < entry.callStack.size(); ++i) {
          const ScriptStackFrame& frame = entry.callStack[i];
          ImGui::PushID(static_cast<int>(i));
          ImGui::TextDisabled("#%zu", i);
          ImGui::SameLine();
          ImGui::TextUnformatted(frame.function.c_str());
          if (frame.location.valid()) {
            ImGui::SameLine();
            ImGui::TextDisabled("%s", trNOOP("at"));
            ImGui::SameLine();
            drawLocation(frame.location);
          }
          ImGui::PopID();
        }
        ImGui::TreePop();
      }
    }
    ImGui::TableNextColumn();
    drawLocation(entry.location);
    ImGui::PopID();
  }
  // Follow scrolls to what's new; opening an entry's call stack doesn't move the view
  if (m_follow && m_log.revision() != m_shownRevision) {
    ImGui::SetScrollHereY(1.f);
  }
  m_shownRevision = m_log.revision();
  ImGui::EndTable();
}
