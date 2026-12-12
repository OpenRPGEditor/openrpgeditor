#include "Editor/Events/Troops/TroopsEVEditor.hpp"

#include "Database/EventCommands/EventDummy.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "orei18n.hpp"

#include <imgui.h>

#include <algorithm>
#include <format>

std::optional<Troop::Page> TroopsEVEditor::s_copiedPage;

Troop::Page TroopsEVEditor::copyPage(const Troop::Page& page) {
  Troop::Page copy;
  copy.setConditions(page.conditions());
  copy.setSpan(page.span());
  TrackedVector<std::shared_ptr<IEventCommand>> commands;
  for (const auto& command : page.list()) {
    commands.emplace_back(command ? command->clone() : nullptr);
  }
  copy.setList(commands);
  return copy;
}

Troop::Page TroopsEVEditor::newPage() {
  Troop::Page page;
  TrackedVector<std::shared_ptr<IEventCommand>> commands;
  commands.emplace_back(std::make_shared<EventDummy>())->setIndent(0);
  page.setList(commands);
  return page;
}

void TroopsEVEditor::setTroop(Troop* troop) {
  if (troop == m_troop) {
    return;
  }
  m_troop = troop;
  // The pages' views are made again for the troop's pages as it's drawn
  m_pages.clear();
  m_selectedPage = 0;
  m_selectPage = 0;
}

void TroopsEVEditor::draw() {
  if (!m_troop) {
    return;
  }
  // A troop always has a page, as the game expects
  if (m_troop->pages().empty()) {
    m_troop->setPages({newPage()});
  }
  // A view for each page, kept as pages are added and deleted
  const int count = static_cast<int>(m_troop->pages().size());
  while (static_cast<int>(m_pages.size()) < count) {
    m_pages.push_back(std::make_unique<TroopsEVPage>());
  }
  m_pages.resize(count);
  m_selectedPage = std::clamp(m_selectedPage, 0, count - 1);

  drawPageButtons();
  ImGui::SameLine();
  if (ImGui::BeginChild("##orpg_troop_event_pages")) {
    if (ImGui::BeginTabBar("##orpg_troop_event_page_tabs", ImGuiTabBarFlags_TabListPopupButton | ImGuiTabBarFlags_FittingPolicyScroll)) {
      for (int i = 0; i < static_cast<int>(m_troop->pages().size()); ++i) {
        const ImGuiTabItemFlags flags = m_selectPage == i ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
        if (ImGui::BeginTabItem(std::format("{}###page_{}", i + 1, i).c_str(), nullptr, flags)) {
          m_selectedPage = i;
          m_pages[i]->draw(*m_troop, i);
          ImGui::EndTabItem();
        }
      }
      m_selectPage.reset();
      if (ImGui::TabItemButton("+", ImGuiTabItemFlags_Trailing | ImGuiTabItemFlags_NoTooltip)) {
        auto pages = m_troop->pages();
        pages.push_back(newPage());
        m_troop->setPages(pages);
        m_selectPage = static_cast<int>(pages.size()) - 1;
      }
      ImGui::EndTabBar();
    }
  }
  ImGui::EndChild();
}

void TroopsEVEditor::drawPageButtons() {
  ImGui::BeginGroup();
  const float width =
      std::max({ImGui::CalcTextSize(trNOOP("Copy Page")).x, ImGui::CalcTextSize(trNOOP("Paste Page")).x, ImGui::CalcTextSize(trNOOP("Delete Page")).x, ImGui::CalcTextSize(trNOOP("Clear Page")).x}) +
      ImGui::GetStyle().FramePadding.x * 2;
  const int selected = m_selectedPage;
  if (ImGui::Button(trNOOP("Copy Page"), {width, 0})) {
    s_copiedPage = copyPage(m_troop->pages()[selected]);
  }
  ImGui::BeginDisabled(!s_copiedPage);
  if (ImGui::Button(trNOOP("Paste Page"), {width, 0})) {
    // Over the page, as the MV editor does
    auto pages = m_troop->pages();
    pages[selected] = copyPage(*s_copiedPage);
    m_troop->setPages(pages);
  }
  ImGui::EndDisabled();
  ImGui::BeginDisabled(m_troop->pages().size() <= 1);
  if (ImGui::Button(trNOOP("Delete Page"), {width, 0})) {
    auto pages = m_troop->pages();
    pages.erase(pages.begin() + selected);
    m_troop->setPages(pages);
    m_pages.erase(m_pages.begin() + selected);
    m_selectPage = std::min(selected, static_cast<int>(pages.size()) - 1);
  }
  ImGui::EndDisabled();
  if (ImGui::Button(trNOOP("Clear Page"), {width, 0})) {
    auto pages = m_troop->pages();
    pages[selected] = newPage();
    m_troop->setPages(pages);
  }
  ImGui::EndGroup();
}
