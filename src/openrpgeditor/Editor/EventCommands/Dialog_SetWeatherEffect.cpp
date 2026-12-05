#include "Editor/EventCommands/Dialog_SetWeatherEffect.hpp"

#include "Database/Database.hpp"
#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"
#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>

void Dialog_SetWeatherEffect::drawContents() {
  GroupBox weatherGroupBox(trNOOP("Weather"), "##set_weather_effect_weather_group", {-1, 0});
  if (weatherGroupBox.begin()) {
    {
      ImGui::HBoxLayout weatherLayout("##set_weather_effect_weather_layout");
      GroupBox typeGroup(trNOOP("Type"), "set_weather_effect_type_group", {ImGui::GetContentRegionAvail().x * 0.5f, 0});
      if (typeGroup.begin()) {
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##set_weather_effect_type_selection", DecodeEnumName(static_cast<WeatherEffect>(m_effect)).c_str())) {
          for (auto& effect : magic_enum::enum_values<WeatherEffect>()) {
            bool selected = m_effect == static_cast<int>(effect);
            if (ImGui::Selectable(DecodeEnumName(effect).c_str(), selected)) {
              m_effect = static_cast<int>(effect);
            }
            if (selected) {
              ImGui::SetItemDefaultFocus();
            }
          }
          ImGui::EndCombo();
        }
      }
      typeGroup.end();
      GroupBox powerGroup(trNOOP("Power"), "set_weather_effect_power", {-1, 0});
      if (powerGroup.begin()) {
        ImGui::SetNextItemWidth(-1);
        if (ImGui::SliderInt("##weather_effect_power_int", &m_power, 1, 9)) {
          m_power = std::clamp(m_power, 1, 9);
        }
      }
      powerGroup.end();
    }
  }
  weatherGroupBox.end();
  GroupBox durationGroupBox(trNOOP("Duration"), "##set_weather_effect_duration_group", {-1, 0});
  if (durationGroupBox.begin()) {
    {
      ImGui::HBoxLayout durationLayout("##set_weather_effect_duration_layout", {-1, 0});
      // We need to calculate the spinbox size based on the text size for the following checkbox, this allows us to dynamically accommodate languages
      const auto checkboxLabel = trNOOP("Wait for Completion");
      const auto width = ImGui::GetContentRegionAvail().x - (ImGui::CalcTextSize(checkboxLabel).x + ImGui::GetFrameHeightWithSpacing() + (ImGui::GetStyle().FramePadding.x * 2));
      ImGui::BeginChild("##set_weather_effect_duration", {0, 0}, ImGuiChildFlags_AutoResizeX | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysAutoResize,
                        ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NavFlattened);
      {
        ImGui::SetNextItemWidth(width);
        if (ImGui::SpinInt("##set_weather_effect_duration", &m_duration, 1, 100, trNOOP("%d frames (1/60 sec)"))) {
          m_duration = std::clamp(m_duration, 1, 999);
        }
      }
      ImGui::EndChild();
      ImGui::Checkbox(checkboxLabel, &m_waitForCompletion);
    }
  }
  durationGroupBox.end();
}

void Dialog_SetWeatherEffect::save() {
  m_command->effect = static_cast<WeatherEffect>(m_effect);
  m_command->power = m_power;
  m_command->duration = m_duration;
  m_command->waitForCompletion = m_waitForCompletion;
}
