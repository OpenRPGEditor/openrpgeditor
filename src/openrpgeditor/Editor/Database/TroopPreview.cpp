#include "Editor/Database/TroopPreview.hpp"

#include "Database/Database.hpp"
#include "Editor/Database/TroopLayout.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "orei18n.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <format>

namespace {
// What an enemy with no image is shown as
constexpr float StandInSize = 64.f;
} // namespace

void TroopPreview::setBattlebacks(const std::string& battleback1, const std::string& battleback2) {
  if (battleback1 != m_battleback1 || !m_battlebackImage1) {
    m_battleback1 = battleback1;
    m_battlebackImage1.emplace(battleback1, Image::Mode::Battleback, false);
  }
  if (battleback2 != m_battleback2 || !m_battlebackImage2) {
    m_battleback2 = battleback2;
    m_battlebackImage2.emplace(battleback2, Image::Mode::Battleback, true);
  }
}

std::optional<Image> TroopPreview::enemyImage(const int enemyId) {
  const Database* database = Database::instance();
  const Enemy* enemy = database && database->enemies ? database->enemies->enemy(enemyId) : nullptr;
  if (!enemy || enemy->battlerName().empty()) {
    return std::nullopt;
  }
  const bool sideView = database->system && database->system->optSideView();
  Image image(enemy->battlerName(), sideView ? Image::Mode::SVEnemy : Image::Mode::Enemy, false, enemy->battlerHue());
  if (!image) {
    return std::nullopt;
  }
  return image;
}

ImVec2 TroopPreview::enemySize(const int enemyId) {
  if (const auto image = enemyImage(enemyId)) {
    return {static_cast<float>(image->imageWidth()), static_cast<float>(image->imageHeight())};
  }
  return {StandInSize, StandInSize};
}

int TroopPreview::memberAt(const Troop& troop, const ImVec2& point) const {
  const auto& members = troop.members();
  for (int i = static_cast<int>(members.size()) - 1; i >= 0; --i) {
    const ImVec2 size = enemySize(members[i].enemyId());
    const ImVec2 min{members[i].x() - size.x / 2.f, members[i].y() - size.y};
    if (ImRect(min, min + size).Contains(point)) {
      return i;
    }
  }
  return -1;
}

void TroopPreview::draw(Troop& troop, const ImVec2& size) {
  auto& members = troop.members();
  if (m_selected >= static_cast<int>(members.size())) {
    m_selected = -1;
  }

  ImGui::InvisibleButton("##troop_preview", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
  const ImRect rect{ImGui::GetItemRectMin(), ImGui::GetItemRectMax()};
  // The game's screen, as large as fits, in the middle
  constexpr ImVec2 Screen{static_cast<float>(TroopLayout::ScreenWidth), static_cast<float>(TroopLayout::ScreenHeight)};
  const float scale = std::min(rect.GetWidth() / Screen.x, rect.GetHeight() / Screen.y);
  const ImVec2 origin = ImFloor(rect.GetCenter() - Screen * scale * 0.5f);
  const auto toScreen = [&](const ImVec2& point) { return origin + point * scale; };
  const auto toGame = [&](const ImVec2& point) { return (point - origin) / scale; };
  const ImVec2 mouse = toGame(ImGui::GetIO().MousePos);

  // Selecting and dragging
  if (ImGui::IsItemClicked(ImGuiMouseButton_Left) || ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
    m_selected = memberAt(troop, mouse);
    if (m_selected >= 0 && ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
      m_dragging = m_selected;
      m_dragOffset = mouse - ImVec2{static_cast<float>(members[m_selected].x()), static_cast<float>(members[m_selected].y())};
    }
    if (m_selected >= 0 && ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
      m_menuMember = m_selected;
      ImGui::OpenPopup("##troop_member_menu");
    }
  }
  if (m_dragging >= 0 && m_dragging < static_cast<int>(members.size())) {
    if (ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
      // Kept on the screen
      const ImVec2 to = mouse - m_dragOffset;
      const int x = std::clamp(static_cast<int>(std::lround(to.x)), 0, TroopLayout::ScreenWidth);
      const int y = std::clamp(static_cast<int>(std::lround(to.y)), 0, TroopLayout::ScreenHeight);
      members[m_dragging].setX(x);
      members[m_dragging].setY(y);
    } else {
      m_dragging = -1;
    }
  }

  ImDrawList* drawList = ImGui::GetWindowDrawList();
  drawList->AddRectFilled(rect.Min, rect.Max, ImGui::GetColorU32(ImGuiCol_FrameBg));
  const ImRect screen{origin, origin + Screen * scale};
  drawList->PushClipRect(screen.Min, screen.Max, true);
  drawList->AddRectFilled(screen.Min, screen.Max, IM_COL32_BLACK);
  // The battlebacks, in the middle of the screen
  for (const auto* battleback : {&m_battlebackImage1, &m_battlebackImage2}) {
    if (*battleback && **battleback) {
      const ImVec2 imageSize{static_cast<float>((*battleback)->imageWidth()), static_cast<float>((*battleback)->imageHeight())};
      const ImVec2 min = toScreen((Screen - imageSize) * 0.5f);
      drawList->AddImage((*battleback)->texture(), min, min + imageSize * scale);
    }
  }
  // The enemies, by the middle of their bottom edge, those that appear halfway faded
  for (int i = 0; i < static_cast<int>(members.size()); ++i) {
    const auto& member = members[i];
    const ImVec2 bottom{static_cast<float>(member.x()), static_cast<float>(member.y())};
    const auto image = enemyImage(member.enemyId());
    const ImVec2 imageSize = image ? ImVec2{static_cast<float>(image->imageWidth()), static_cast<float>(image->imageHeight())} : ImVec2{StandInSize, StandInSize};
    const ImVec2 min = toScreen(bottom - ImVec2{imageSize.x / 2.f, imageSize.y});
    const ImVec2 max = min + imageSize * scale;
    const ImU32 tint = member.hidden() ? IM_COL32(255, 255, 255, 128) : IM_COL32_WHITE;
    if (image) {
      drawList->AddImage(image->texture(), min, max, {0.f, 0.f}, {1.f, 1.f}, tint);
    } else {
      drawList->AddRectFilled(min, max, ImGui::GetColorU32(ImGuiCol_Button, member.hidden() ? 0.5f : 1.f));
    }
    if (i == m_selected) {
      drawList->AddRect(min - ImVec2{1.f, 1.f}, max + ImVec2{1.f, 1.f}, ImGui::GetColorU32(ImGuiCol_NavCursor), 0.f, 0, ImGui::GetScaledValue(2.f));
    }
    // Their number, as the battle event's enemy conditions count them
    const std::string number = std::format("{}", i + 1);
    const ImVec2 at = min + ImGui::GetStyle().FramePadding * 0.5f;
    drawList->AddText(at + ImVec2{1.f, 1.f}, IM_COL32_BLACK, number.c_str());
    drawList->AddText(at, IM_COL32_WHITE, number.c_str());
  }
  drawList->PopClipRect();

  if (ImGui::IsItemHovered() && m_dragging < 0) {
    if (const int hovered = memberAt(troop, mouse); hovered >= 0) {
      ImGui::SetTooltip("%s", std::format("#{} {} ({}, {}){}", hovered + 1, Database::instance()->enemyNameOrId(members[hovered].enemyId()), members[hovered].x(), members[hovered].y(),
                                          members[hovered].hidden() ? tr(", appears halfway") : std::string{})
                                  .c_str());
    }
  }

  if (ImGui::BeginPopup("##troop_member_menu")) {
    if (m_menuMember >= 0 && m_menuMember < static_cast<int>(members.size())) {
      if (ImGui::MenuItem(trNOOP("Appear Halfway"), nullptr, members[m_menuMember].hidden())) {
        members[m_menuMember].setHidden(!members[m_menuMember].hidden());
      }
      if (ImGui::MenuItem(trNOOP("Remove"))) {
        auto copy = members;
        copy.erase(copy.begin() + m_menuMember);
        troop.setMembers(copy);
        m_selected = -1;
      }
    }
    ImGui::EndPopup();
  }
}
