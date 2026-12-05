#include "Editor/EventCommands/Dialog_ChangeProfile.hpp"

#include "Database/Database.hpp"

#include "Editor/CommonUI/GroupBox.hpp"
#include "Editor/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <tuple>
void Dialog_ChangeProfile::drawContents() {
  GroupBox actorGroupBox(trNOOP("Actor"), "##change_profile_actor_group", {-1, 0});
  if (actorGroupBox.begin()) {
    ImGui::PushID("##change_profile_selection_actor");
    if (ImGui::EllipsesButton(Database::instance()->actorNameAndId(m_actor).c_str(), ImVec2{-1, 0})) {
      m_actorPicker = ActorPicker(Database::instance()->actors->actorList(), m_actor);
      m_actorPicker->setOpen(true);
    }
    ImGui::PopID();
  }
  actorGroupBox.end();
  GroupBox profileGroupBox(trNOOP("Profile"), "##change_profile_profile_group", {-1, 0});
  if (profileGroupBox.begin()) {
    ImGui::InputTextMultiline("##profile_input", &m_profile, ImVec2{-1, ImGui::GetTextLineHeightWithSpacing() * 2}, ImGuiInputTextFlags_CallbackEdit, multilineTextCallback);
  }
  profileGroupBox.end();
}

void Dialog_ChangeProfile::save() {
  m_command->actor = m_actor;
  m_command->profile = m_profile;
}

void Dialog_ChangeProfile::drawPickers() {
  if (m_actorPicker) {
    auto [closed, confirmed] = m_actorPicker->draw();
    if (closed) {
      if (confirmed) {
        m_actor = m_actorPicker->selection();
        m_actorPicker.reset();
      }
      m_actorPicker.reset();
    }
  }
}

int Dialog_ChangeProfile::multilineTextCallback(ImGuiInputTextCallbackData* data) {
  std::string multilineText;
  multilineText.resize(data->BufTextLen);
  strncpy(multilineText.data(), data->Buf, data->BufTextLen);

  auto profileLines = splitString(multilineText, '\n');
  multilineText.clear();
  bool dirty = false;
  if (profileLines.size() >= 2) {
    profileLines.resize(2);
    dirty = true;
  }
  for (int i = 0; const auto& line : profileLines) {
    multilineText += i > 0 ? "\n" + line : line;
    ++i;
  }

  if (dirty) {
    memset(data->Buf, 0, data->BufSize);
    strncpy(data->Buf, multilineText.c_str(), multilineText.length());
    data->BufTextLen = strlen(data->Buf);
    data->BufDirty = true;
    data->CursorPos = data->BufTextLen;
  }
  return 0;
}
