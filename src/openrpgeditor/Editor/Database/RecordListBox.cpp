#include "Editor/Database/RecordListBox.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include "orei18n.hpp"

#include <algorithm>
#include <format>
#include <numeric>

RecordListBox::RecordListBox(std::string title, std::string id, const int maximumLimit)
: m_title(std::move(title))
, m_id(std::move(id))
, m_maximumLimit(maximumLimit)
, m_maximumDialog(m_id + "_change_maximum", 30, 4) {}

std::vector<int> RecordListBox::allIds(const int count) {
  std::vector<int> ids(std::max(0, count));
  std::iota(ids.begin(), ids.end(), 1);
  return ids;
}

RecordListBox::Result RecordListBox::draw(const std::span<const int> ids, const int count, const int selectedId, const std::function<std::string(int)>& label,
                                          const std::function<bool(int)>& isHeader) {
  Result result;
  // Like the pickers in the event command dialogs, the dialog comes first so what it does shows up in the same frame
  result.maximum = drawChangeMaximumDialog();

  ImGui::PushID(m_id.c_str());
  GroupBox group(m_title, "##record_list_group", {-FLT_MIN, -FLT_MIN});
  if (group.begin()) {
    const float buttonHeight = ImGui::GetFrameHeightWithSpacing();
    if (ImGui::BeginChild("##record_list", {-FLT_MIN, -buttonHeight}, ImGuiChildFlags_FrameStyle)) {
      if (std::exchange(m_scrollToTop, false)) {
        ImGui::SetScrollY(0.f);
      }
      ImGuiListClipper clipper;
      clipper.Begin(static_cast<int>(ids.size()));
      while (clipper.Step()) {
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
          const int id = ids[row];
          ImGui::PushID(id);
          // Category headers stand out by being inverted
          const bool header = isHeader && isHeader(id);
          if (header) {
            const auto invert = [](ImVec4 color, const float alpha) { return ImVec4{1.f - color.x, 1.f - color.y, 1.f - color.z, color.w * alpha}; };
            ImGui::PushStyleColor(ImGuiCol_Text, invert(ImGui::GetStyleColorVec4(ImGuiCol_Text), 1.f));
            ImGui::PushStyleColor(ImGuiCol_Header, invert(ImGui::GetStyleColorVec4(ImGuiCol_Header), .75f));
            ImGui::PushStyleColor(ImGuiCol_HeaderHovered, invert(ImGui::GetStyleColorVec4(ImGuiCol_HeaderHovered), .75f));
            ImGui::PushStyleColor(ImGuiCol_HeaderActive, invert(ImGui::GetStyleColorVec4(ImGuiCol_HeaderActive), .75f));
          }
          const bool selected = id == selectedId;
          if ((ImGui::Selectable(label(id).c_str(), selected || header, ImGuiSelectableFlags_SelectOnNav) || (ImGui::IsItemFocused() && !selected)) && !selected) {
            result.selected = id;
          }
          if (header) {
            ImGui::PopStyleColor(4);
          }
          ImGui::PopID();
        }
      }
    }
    ImGui::EndChild();
    if (ImGui::Button(trNOOP("Change Maximum..."), {-FLT_MIN, 0})) {
      m_maximum = count;
      m_maximumDialogOpen = true;
    }
  }
  group.end();
  ImGui::PopID();
  return result;
}

void RecordListBox::drawColumn(const int count, const int selectedId, const std::function<std::string(int)>& label, const std::function<void(int)>& select, const std::function<void(int)>& resize) {
  // Wide enough for a name of about 22 characters to begin with
  const float width = ImGui::CalcTextSize("ABCDEFGHIJKLMNOPQRSTUV").x + ImGui::GetStyle().ItemSpacing.x * 2;
  if (ImGui::BeginChild(std::format("{}_column", m_id).c_str(), {width, 0}, ImGuiChildFlags_ResizeX, ImGuiWindowFlags_NoScrollbar)) {
    const auto ids = allIds(count);
    const auto [selected, maximum] = draw(ids, count, selectedId, label);
    if (selected) {
      select(*selected);
    }
    if (maximum) {
      const int id = selectedId > 0 ? selectedId : 1;
      resize(*maximum);
      select(std::min(id, *maximum));
    }
  }
  ImGui::EndChild();
}

std::optional<int> RecordListBox::drawChangeMaximumDialog() {
  std::optional<int> result;
  if (!m_maximumDialogOpen) {
    return result;
  }
  if (m_maximumDialog.begin(trNOOP("Change Maximum"), m_maximumDialogOpen)) {
    GroupBox group(trNOOP("Maximum"), "##change_maximum_group", {-FLT_MIN, 0});
    if (group.begin()) {
      ImGui::SetNextItemWidth(-FLT_MIN);
      if (ImGui::SpinInt("##change_maximum_value", &m_maximum)) {
        m_maximum = std::clamp(m_maximum, 1, m_maximumLimit);
      }
      ImGui::TextDisabled("%s", trNOOP("Records past the new maximum are removed."));
    }
    group.end();
    if (const auto button = m_maximumDialog.end(); button == ModalDialog::Button::Ok) {
      result = m_maximum;
      m_maximumDialogOpen = false;
    } else if (button == ModalDialog::Button::Cancel) {
      m_maximumDialogOpen = false;
    }
  }
  return result;
}
