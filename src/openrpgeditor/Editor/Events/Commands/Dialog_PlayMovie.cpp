#include "Editor/Events/Commands/Dialog_PlayMovie.hpp"

#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "IconsFontAwesome6.h"

#include <imgui.h>

#include <format>

void Dialog_PlayMovie::refresh() {
  m_movies = m_movieDir->getDirectoryContents();
  m_folders = m_movieDir->getDirectories();
  m_selectedFolder = -1;
}

void Dialog_PlayMovie::drawContents() {
  if (!ImGui::BeginTable("##movie_contents", 1, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY,
                         ImVec2{-1, ImGui::GetTextLineHeightWithSpacing() * 16})) {
    return;
  }
  ImGui::TableSetupScrollFreeze(1, 0);
  ImGui::TableSetupColumn(trNOOP("File"));
  ImGui::TableNextRow();
  ImGui::TableNextColumn();

  constexpr auto flags = static_cast<int>(ImGuiSelectableFlags_SelectOnNav) | ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_SelectOnClick;
  ImGui::BeginDisabled(m_movieDir->isParentDirectory());
  if (ImGui::Selectable("↰ ..", false, flags) && ImGui::GetMouseClickedCount(ImGuiMouseButton_Left) >= 2) {
    m_movieDir->moveUp();
    refresh();
  }
  ImGui::EndDisabled();
  for (int i = 0; i < static_cast<int>(m_folders.size()); ++i) {
    if (ImGui::Selectable(std::format("{} {}", ICON_FA_FOLDER_OPEN, m_folders[i]).c_str(), m_selectedFolder == i, flags)) {
      m_selectedFolder = i;
    }
    if (m_selectedFolder == i && ImGui::GetMouseClickedCount(ImGuiMouseButton_Left) >= 2) {
      m_movieDir->setDirectory(i);
      refresh();
      break;
    }
  }

  // Double clicking a movie, or None, picks it and closes the dialog
  constexpr auto itemFlags = ImGuiSelectableFlags_AllowOverlap | ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick;
  if (ImGui::SelectableWithBorder(trNOOP("None"), m_selected == 0, itemFlags)) {
    m_selected = 0;
    m_movie.clear();
    if (ImGui::GetMouseClickedCount(ImGuiMouseButton_Left) >= 2) {
      accept();
    }
  }
  if (m_selected == 0) {
    ImGui::SetItemDefaultFocus();
  }
  for (int n = 0; n < static_cast<int>(m_movies.size()); n++) {
    ImGui::TableNextColumn();
    const bool isSelected = m_selected == n + 1;
    if (ImGui::SelectableWithBorder(m_movies[n].c_str(), isSelected, itemFlags)) {
      m_selected = n + 1;
      const auto& prefix = m_movieDir->getPathPrefix();
      m_movie = prefix.empty() ? m_movies[n] : prefix + "/" + m_movies[n];
      if (ImGui::GetMouseClickedCount(ImGuiMouseButton_Left) >= 2) {
        accept();
      }
    }
    if (isSelected) {
      ImGui::SetItemDefaultFocus();
    }
  }
  ImGui::EndTable();
}
