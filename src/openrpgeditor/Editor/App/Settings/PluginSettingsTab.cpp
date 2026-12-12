#include "Editor/App/Settings/PluginSettingsTab.hpp"

#include "Editor/App/Managers/SettingsManager.hpp"
#include "Editor/Scripting/Plugins/EditorPluginManager.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>

#include <algorithm>

void PluginSettingsTab::draw() {
  GroupBox developer(trNOOP("Plugin Developer Mode"), "##plugin_developer_mode", {-1, 0});
  if (developer.begin()) {
    bool developerMode = SettingsManager::instance().getValue<bool>(EditorPluginManager::DeveloperModeSetting, false);
    if (ImGui::Checkbox(trNOOP("Enable plugin developer mode"), &developerMode)) {
      SettingsManager::instance().setValue(EditorPluginManager::DeveloperModeSetting, developerMode);
      emit_signal(onValueChanged);
    }
    ImGui::PushTextWrapPos(ImGui::GetContentRegionAvail().x);
    ImGui::TextDisabled("%s", trNOOP("The tools for writing plugins: the script debugger, how each plugin is linked, and exporting a plugin to ship as bytecode only. "
                                     "Every plugin's bytecode is also saved when it's built, so it can be shipped compiled."));
    ImGui::PopTextWrapPos();
  }
  developer.end();

  GroupBox timeLimit(trNOOP("Time Limit"), "##plugin_time_limit", {-1, 0});
  if (timeLimit.begin()) {
    ImGui::FormLayout form("##plugin_time_limit_form");
    form.addRow(trNOOP("Seconds"));
    int seconds = SettingsManager::instance().getValue<int>(EditorPluginManager::TimeLimitSetting, 5);
    if (ImGui::SpinInt("##plugin_time_limit_seconds", &seconds, 1, 10)) {
      SettingsManager::instance().setValue(EditorPluginManager::TimeLimitSetting, std::clamp(seconds, 0, 600));
      emit_signal(onValueChanged);
    }
    form.addRow();
    ImGui::PushTextWrapPos(ImGui::GetContentRegionAvail().x);
    ImGui::TextDisabled("%s", trNOOP("A plugin that runs longer than this at once is stopped, so one stuck in a loop doesn't hang the editor. 0 means no limit."));
    ImGui::PopTextWrapPos();
  }
  timeLimit.end();
}
