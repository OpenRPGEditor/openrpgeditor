#include "Editor/Events/Commands/Dialog_SetWeatherEffect.hpp"

#include "Database/Database.hpp"
#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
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
  m_durationGroup.draw();
}

void Dialog_SetWeatherEffect::save() {
  m_command->effect = static_cast<WeatherEffect>(m_effect);
  m_command->power = m_power;
  m_command->duration = m_durationGroup.duration();
  m_command->waitForCompletion = m_durationGroup.waitForCompletion();
}
