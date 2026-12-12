#include "Editor/App/Settings/ToolBarSettingsTab.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include "Editor/Widgets/ImGuiExt/ToolBar.hpp"

#include <imgui.h>
#include <imgui_internal.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <format>
#include <map>
#include <utility>
#include <vector>

namespace {
// An action or a separator dragged from the list of actions, by ID
constexpr auto NewItemPayload = "ORE_TOOLBAR_NEW_ITEM";
// One of a toolbar's buttons, by its index
constexpr auto MovedItemPayload = "ORE_TOOLBAR_MOVED_ITEM";

// An action as the editor lists it: its icon and name, or just its name when its button is the name
std::string actionLabel(const ImGui::ToolBarAction& action) { return action.text == action.displayName() ? action.text : std::format("{}  {}", action.text, action.displayName()); }

bool matches(const ImGui::ToolBarAction& action, const std::string& search) {
  if (search.empty()) {
    return true;
  }
  const auto lower = [](const unsigned char c) { return std::tolower(c); };
  const auto contains = [&](const std::string& text) { return !std::ranges::search(text, search, {}, lower, lower).empty(); };
  return contains(action.displayName()) || contains(action.category) || contains(action.toolTip);
}

void itemLabel(const ImGui::ToolBarManager& toolBars, const std::string& item) {
  if (item == ImGui::ToolBar::Separator) {
    ImGui::TextDisabled("%s", trNOOP("Separator"));
  } else if (const ImGui::ToolBarAction* action = toolBars.action(item)) {
    ImGui::TextUnformatted(actionLabel(*action).c_str());
  } else {
    // Kept for when it's registered again, such as a plugin's that isn't loaded
    ImGui::TextDisabled("%s %s", item.c_str(), trNOOP("(not available)"));
  }
}
} // namespace

void ToolBarSettingsTab::changed(ImGui::ToolBar& toolBar, std::vector<std::string> items) {
  toolBar.setItems(std::move(items));
  ImGui::MarkIniSettingsDirty();
}

void ToolBarSettingsTab::insert(ImGui::ToolBar& toolBar, const std::string& item, const int index) {
  std::vector<std::string> items = toolBar.items();
  // An action is on a toolbar once; a separator can be anywhere
  if (item != ImGui::ToolBar::Separator && std::ranges::find(items, item) != items.end()) {
    return;
  }
  const int at = index < 0 || index > static_cast<int>(items.size()) ? static_cast<int>(items.size()) : index;
  items.insert(items.begin() + at, item);
  m_selectedItem = at;
  changed(toolBar, std::move(items));
}

void ToolBarSettingsTab::draw() {
  if (m_selectedToolBar.empty() || !m_toolBars.toolBar(m_selectedToolBar)) {
    m_selectedToolBar = m_toolBars.toolBars().empty() ? std::string{} : m_toolBars.toolBars().front()->id();
    m_selectedItem = -1;
  }
  ImGui::ToolBar* toolBar = m_toolBars.toolBar(m_selectedToolBar);

  // The Settings dialog sizes itself to its tabs, so the two halves have widths of their own, side by side
  const float half = ImGui::GetFontSize() * 22;
  GroupBox actions(trNOOP("Actions"), "##toolbar_editor_actions", {half, 0});
  if (actions.begin()) {
    drawActions(toolBar);
  }
  actions.end();

  ImGui::SameLine();
  GroupBox buttons(trNOOP("Toolbar"), "##toolbar_editor_toolbar", {half, 0});
  if (buttons.begin()) {
    drawToolBarChoice();
    if ((toolBar = m_toolBars.toolBar(m_selectedToolBar))) {
      drawItems(*toolBar);
    }
  }
  buttons.end();
}

void ToolBarSettingsTab::drawActions(ImGui::ToolBar* toolBar) {
  ImGui::SetNextItemWidth(-1);
  ImGui::InputTextWithHint("##toolbar_editor_search", trNOOP("Search actions"), &m_search);

  ImGui::BeginChild("##toolbar_editor_action_list", {-1, ImGui::GetTextLineHeightWithSpacing() * 18}, ImGuiChildFlags_Borders);
  // A separator, which can go on a toolbar any number of times
  ImGui::Selectable("##separator", false, ImGuiSelectableFlags_AllowDoubleClick);
  if (toolBar && ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
    insert(*toolBar, std::string(ImGui::ToolBar::Separator));
  }
  if (ImGui::BeginDragDropSource()) {
    ImGui::SetDragDropPayload(NewItemPayload, ImGui::ToolBar::Separator.data(), ImGui::ToolBar::Separator.size());
    ImGui::TextUnformatted(trNOOP("Separator"));
    ImGui::EndDragDropSource();
  }
  ImGui::SameLine(ImGui::GetStyle().FramePadding.x);
  ImGui::TextDisabled("%s", trNOOP("Separator"));

  // By category, in the order they were registered
  std::vector<std::string> categories;
  std::map<std::string, std::vector<const ImGui::ToolBarAction*>> byCategory;
  for (const ImGui::ToolBarAction& action : m_toolBars.actions()) {
    if (!matches(action, m_search)) {
      continue;
    }
    const std::string category = action.category.empty() ? trNOOP("Other") : action.category;
    if (!byCategory.contains(category)) {
      categories.push_back(category);
    }
    byCategory[category].push_back(&action);
  }
  for (const std::string& category : categories) {
    ImGui::SetNextItemOpen(true, ImGuiCond_Appearing);
    if (!m_search.empty()) {
      ImGui::SetNextItemOpen(true);
    }
    if (!ImGui::TreeNodeEx(category.c_str(), ImGuiTreeNodeFlags_SpanAvailWidth)) {
      continue;
    }
    for (const ImGui::ToolBarAction* action : byCategory[category]) {
      ImGui::PushID(action->id.c_str());
      const auto& items = toolBar ? toolBar->items() : std::vector<std::string>{};
      const bool onToolBar = std::ranges::find(items, action->id) != items.end();
      ImGui::Selectable("##action", false, ImGuiSelectableFlags_AllowDoubleClick);
      if (toolBar && !onToolBar && ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        insert(*toolBar, action->id);
      }
      if (!action->toolTip.empty()) {
        ImGui::SetItemTooltip("%s", action->toolTip.c_str());
      }
      if (!onToolBar && ImGui::BeginDragDropSource()) {
        ImGui::SetDragDropPayload(NewItemPayload, action->id.data(), action->id.size());
        ImGui::TextUnformatted(actionLabel(*action).c_str());
        ImGui::EndDragDropSource();
      }
      ImGui::SameLine(ImGui::GetStyle().FramePadding.x + ImGui::GetTreeNodeToLabelSpacing());
      // Those on the chosen toolbar already are dimmed: an action goes on a toolbar once
      ImGui::BeginDisabled(onToolBar);
      ImGui::TextUnformatted(actionLabel(*action).c_str());
      ImGui::EndDisabled();
      ImGui::PopID();
    }
    ImGui::TreePop();
  }
  ImGui::EndChild();

  // Dragging a button back here takes it off the toolbar
  if (toolBar && ImGui::BeginDragDropTarget()) {
    if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(MovedItemPayload)) {
      std::vector<std::string> items = toolBar->items();
      if (const int index = *static_cast<const int*>(payload->Data); index >= 0 && index < static_cast<int>(items.size())) {
        items.erase(items.begin() + index);
        m_selectedItem = -1;
        changed(*toolBar, std::move(items));
      }
    }
    ImGui::EndDragDropTarget();
  }
  ImGui::TextDisabled("%s", trNOOP("Drag an action onto the toolbar, or double click it."));
}

void ToolBarSettingsTab::drawToolBarChoice() {
  ImGui::ToolBar* toolBar = m_toolBars.toolBar(m_selectedToolBar);
  ImGui::HBoxLayout row("##toolbar_editor_choice", {-1, 0});
  // The toolbar's name takes what the buttons beside it leave
  const float nameWidth = row.addWidget(1.f);
  const float width = nameWidth > 0.f ? nameWidth : ImGui::GetFontSize() * 10;
  if (m_renaming && toolBar) {
    ImGui::SetNextItemWidth(width);
    if (std::exchange(m_focusRename, false)) {
      ImGui::SetKeyboardFocusHere();
    }
    ImGui::InputText("##toolbar_editor_title", &m_newTitle);
    // Enter or clicking away keeps the new title, Escape the old one
    if (ImGui::IsItemDeactivated()) {
      if (!ImGui::IsKeyPressed(ImGuiKey_Escape) && !m_newTitle.empty()) {
        toolBar->setTitle(m_newTitle);
        ImGui::MarkIniSettingsDirty();
      }
      m_renaming = false;
    }
  } else {
    ImGui::SetNextItemWidth(width);
    if (ImGui::BeginCombo("##toolbar_editor_toolbars", toolBar ? toolBar->title().c_str() : "")) {
      for (const auto& each : m_toolBars.toolBars()) {
        if (ImGui::Selectable(std::format("{}##{}", each->title(), each->id()).c_str(), each->id() == m_selectedToolBar)) {
          m_selectedToolBar = each->id();
          m_selectedItem = -1;
        }
      }
      ImGui::EndCombo();
    }
  }

  row.addWidget();
  if (ImGui::Button(trNOOP("New"))) {
    ImGui::ToolBar& added = m_toolBars.addUserToolBar(std::format("{} {}", trNOOP("Toolbar"), m_toolBars.toolBars().size() + 1));
    m_selectedToolBar = added.id();
    m_selectedItem = -1;
    m_newTitle = added.title();
    m_renaming = true;
    m_focusRename = true;
  }
  ImGui::SetItemTooltip("%s", trNOOP("Make a toolbar of your own"));
  if (toolBar && toolBar->isUserToolBar()) {
    row.addWidget();
    if (ImGui::Button(trNOOP("Rename"))) {
      m_newTitle = toolBar->title();
      m_renaming = true;
      m_focusRename = true;
    }
    row.addWidget();
    if (ImGui::Button(trNOOP("Delete"))) {
      m_toolBars.removeUserToolBar(toolBar->id());
      m_selectedToolBar.clear();
      m_renaming = false;
    }
  } else if (toolBar) {
    row.addWidget();
    ImGui::BeginDisabled(!toolBar->hasCustomItems());
    if (ImGui::Button(trNOOP("Reset"))) {
      toolBar->resetItems();
      m_selectedItem = -1;
      ImGui::MarkIniSettingsDirty();
    }
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("%s", trNOOP("Go back to the toolbar's default buttons"));
  }
}

void ToolBarSettingsTab::drawItems(ImGui::ToolBar& toolBar) {
  const std::vector<std::string> items = toolBar.items();
  ImGui::BeginChild("##toolbar_editor_items", {-1, ImGui::GetTextLineHeightWithSpacing() * 16}, ImGuiChildFlags_Borders);
  // Dropping on a button puts what's dropped before it; past the last one, at the end
  const auto acceptDrop = [&](const int index) {
    if (!ImGui::BeginDragDropTarget()) {
      return;
    }
    if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(NewItemPayload)) {
      insert(toolBar, std::string(static_cast<const char*>(payload->Data), payload->DataSize), index);
    } else if (const ImGuiPayload* moved = ImGui::AcceptDragDropPayload(MovedItemPayload)) {
      std::vector<std::string> reordered = items;
      const int from = *static_cast<const int*>(moved->Data);
      if (from >= 0 && from < static_cast<int>(reordered.size()) && from != index) {
        std::string item = reordered[from];
        reordered.erase(reordered.begin() + from);
        const int to = index < 0 ? static_cast<int>(reordered.size()) : (from < index ? index - 1 : index);
        reordered.insert(reordered.begin() + std::clamp(to, 0, static_cast<int>(reordered.size())), std::move(item));
        m_selectedItem = std::clamp(to, 0, static_cast<int>(reordered.size()) - 1);
        changed(toolBar, std::move(reordered));
      }
    }
    ImGui::EndDragDropTarget();
  };
  for (int i = 0; i < static_cast<int>(items.size()); ++i) {
    ImGui::PushID(i);
    if (ImGui::Selectable("##item", m_selectedItem == i)) {
      m_selectedItem = i;
    }
    if (ImGui::BeginDragDropSource()) {
      ImGui::SetDragDropPayload(MovedItemPayload, &i, sizeof(i));
      itemLabel(m_toolBars, items[i]);
      ImGui::EndDragDropSource();
    }
    acceptDrop(i);
    ImGui::SameLine(ImGui::GetStyle().FramePadding.x);
    itemLabel(m_toolBars, items[i]);
    ImGui::PopID();
  }
  if (items.empty()) {
    ImGui::TextDisabled("%s", trNOOP("No buttons. Drag actions here."));
  }
  // The rest of the list takes drops at the end
  ImGui::Dummy(ImMax(ImGui::GetContentRegionAvail(), ImVec2{1, ImGui::GetTextLineHeight()}));
  acceptDrop(-1);
  ImGui::EndChild();

  ImGui::HBoxLayout row("##toolbar_editor_item_buttons", {-1, 0});
  const bool selected = m_selectedItem >= 0 && m_selectedItem < static_cast<int>(items.size());
  const auto move = [&](const int offset) {
    std::vector<std::string> reordered = items;
    std::swap(reordered[m_selectedItem], reordered[m_selectedItem + offset]);
    m_selectedItem += offset;
    changed(toolBar, std::move(reordered));
  };
  row.addWidget();
  ImGui::BeginDisabled(!selected || m_selectedItem == 0);
  if (ImGui::Button(trNOOP("Move Up"))) {
    move(-1);
  }
  ImGui::EndDisabled();
  row.addWidget();
  ImGui::BeginDisabled(!selected || m_selectedItem + 1 >= static_cast<int>(items.size()));
  if (ImGui::Button(trNOOP("Move Down"))) {
    move(1);
  }
  ImGui::EndDisabled();
  row.addWidget();
  ImGui::BeginDisabled(!selected);
  if (ImGui::Button(trNOOP("Remove"))) {
    std::vector<std::string> remaining = items;
    remaining.erase(remaining.begin() + m_selectedItem);
    m_selectedItem = std::min(m_selectedItem, static_cast<int>(remaining.size()) - 1);
    changed(toolBar, std::move(remaining));
  }
  ImGui::EndDisabled();
  row.addWidget(1.f);
  bool visible = toolBar.isVisible();
  if (ImGui::Checkbox(trNOOP("Shown"), &visible)) {
    toolBar.setVisible(visible);
    ImGui::MarkIniSettingsDirty();
  }
}
