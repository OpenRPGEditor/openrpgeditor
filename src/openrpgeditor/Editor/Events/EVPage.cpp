#include "Editor/Events/EVPage.hpp"

#include "Editor/Widgets/GroupBox.hpp"
#include "Editor/Events/EventEditor.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "Editor/Widgets/ImGuiExt/Layouts.hpp"
#include "Editor/App/MainWindow.hpp"

#include <format>
#include <string>

#include "imgui.h"
#include "imgui_internal.h"

#include "Database/EventPage.hpp"

int EVPage::mNextID = 0;

EVPage::EVPage(EventPage* page)
: IPageEditor(page) {
  m_commandEditor.setCommands(&m_page->list());
  if (m_page->name().empty()) {
    strncpy(m_pageNameBuf, m_page->name().data(), 4096);
  }
  if (page->image().tileId() != 0) {
    m_characterSheet = CharacterSheet({}, page->image().tileId());
  } else if (!page->image().characterName().empty()) {
    m_characterSheet = CharacterSheet(page->image().characterName());
  }
  m_uid = mNextID++;
}

std::tuple<bool, bool> EVPage::draw(bool canDelete, int index) {
  if (m_routeDialog) {
    if (auto [closed, confirmed] = m_routeDialog->draw(); closed) {
      if (confirmed) {
        // m_page->conditions().setActorId(m_actorPicker->selection());
      }
      m_routeDialog.reset();
    }
  }

  if (!m_actorButton) {
    m_actorButton.emplace();
    m_actorButton->setSize(80, 102);
  }

  if (!m_actorButton->hasCompositeTextures() && m_characterSheet) {
    auto [min, _] = m_characterSheet.getRectForCharacter(m_page->image().characterIndex(), m_page->image().pattern(), m_page->image().direction());

    if (m_characterSheet.isTileSheet()) {
      const auto [newMin, _] = m_characterSheet.getRectForTile(m_page->image().tileId());
      min = newMin;
    } else {
      m_page->image().setTileId(0);
    }
    const auto size = !m_characterSheet.isTileSheet() ? Point{m_characterSheet.characterWidth(), m_characterSheet.characterHeight()} : Point{48, 48};
    m_actorButton->setTexturesToComposite(
        {{m_characterSheet.texture(), size, {static_cast<int>(min.x() * m_characterSheet.texture().width()), static_cast<int>(min.y() * m_characterSheet.texture().height())}}});
  } else if (!m_characterSheet) {
    m_actorButton->clear();
  }

  bool open = true;
  bool* p_open = canDelete ? &open : nullptr;
  std::string title;
  if (!m_page->name().empty()) {
    title = std::format("{}###page_{}", m_page->name(), m_uid);
  } else {
    title = std::format("Page {0}###page_{1}", index + 1, m_uid);
  }

  int flags = 0;
  if (m_selected && m_selectedDirty) {
    flags |= ImGuiTabItemFlags_SetSelected;
    m_selectedDirty = false;
  }
  if (m_page->isModified()) {
    flags |= ImGuiTabItemFlags_UnsavedDocument;
  }
  bool selected = ImGui::BeginTabItem(title.c_str(), p_open, flags);
  m_tabItem = ImGui::TabBarGetCurrentTab(ImGui::GetCurrentTabBar());
  m_layoutIndex = m_tabItem->IndexDuringLayout;
  if (selected) {
    // Pickers are drawn before the contents so a selection made in one shows up in the same frame
    drawPickers();
    // The settings can be made wider, but not narrower than they need, where the group boxes would be squeezed and cut
    // off
    const float minimumWidth = ImGui::GetDPIScaledValue(380);
    ImGui::SetNextWindowSizeConstraints({minimumWidth, 0.f}, {FLT_MAX, FLT_MAX});
    if (ImGui::BeginChild("##event_page_settings_panel", {minimumWidth, 0}, ImGuiChildFlags_ResizeX, ImGuiWindowFlags_HorizontalScrollbar)) {
      drawSettings();
    }
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("##orpg_event_page_commands");
    {
      m_commandEditor.setEvent(m_parent ? m_parent->event() : nullptr);
      m_commandEditor.draw();
    }
    ImGui::EndChild();
    ImGui::EndTabItem();
  }

  return {!open, selected};
}

void EVPage::drawPickers() {
  if (const auto [closed, confirmed] = m_characterPicker.draw(); closed) {
    if (confirmed) {
      m_characterPicker.accept();
      if (m_characterPicker.isTilePick()) {
        m_page->image().setTileId(m_characterPicker.tileId());
        m_page->image().setCharacterName("");
        m_page->image().setPattern(m_characterPicker.selectedPattern());
        m_page->image().setDirection(m_characterPicker.selectedDirection());
        m_characterSheet = CharacterSheet(m_characterPicker.selectedTileSheet(), m_page->image().tileId());
      } else {
        m_page->image().setCharacterIndex(m_characterPicker.character());
        const auto tmpName = m_characterPicker.selectedSheet();
        m_page->image().setPattern(m_characterPicker.selectedPattern());
        m_page->image().setDirection(m_characterPicker.selectedDirection());
        if (m_page->image().characterName() != tmpName) {
          m_page->image().setCharacterName(tmpName);
          m_characterSheet = CharacterSheet(m_page->image().characterName());
        }
      }
      m_actorButton->clear();
    }
  }

  if (m_variableSwitchPicker) {
    if (auto [closed, confirmed] = m_variableSwitchPicker->draw(); closed) {
      if (confirmed) {
        switch (m_variableSwitchSelection) {
        case Switch1:
          m_page->conditions().setSwitch1Id(m_variableSwitchPicker->selection());
          break;
        case Switch2:
          m_page->conditions().setSwitch2Id(m_variableSwitchPicker->selection());
          break;
        case Variable:
          m_page->conditions().setVariableId(m_variableSwitchPicker->selection());
          break;
        }
      }
      m_variableSwitchPicker.reset();
    }
  }
  if (m_itemPicker) {
    if (auto [closed, confirmed] = m_itemPicker->draw(); closed) {
      if (confirmed) {
        m_page->conditions().setItemId(m_itemPicker->selection());
      }
      m_itemPicker.reset();
    }
  }
  if (m_actorPicker) {
    if (auto [closed, confirmed] = m_actorPicker->draw(); closed) {
      if (confirmed) {
        m_page->conditions().setActorId(m_actorPicker->selection());
      }
      m_actorPicker.reset();
    }
  }
}

void EVPage::drawSettings() {
  {
    ImGui::HBoxLayout layout("##event_page_name_row", {ImGui::GetContentRegionAvail().x, 0}, 1.f);
    const float width = layout.addWidget(1.f);
    GroupBox nameGroup(trNOOP("Page Name"), "##event_page_name_group", {std::max(width, ImGui::GetDPIScaledValue(150.f)), 0});
    if (nameGroup.begin()) {
      ImGui::SetNextItemWidth(-FLT_MIN);
      if (ImGui::InputText("##event_page_name_edit", m_pageNameBuf, sizeof(m_pageNameBuf))) {
        m_page->setName(m_pageNameBuf);
      }
      ImGui::SetItemTooltip("%s", trNOOP("Page names are an Open RPG Editor addition and will not be viewable in RPG Maker MV/MZ"));
    }
    nameGroup.end();
    layout.addWidget();
    if (ImGui::Button(trNOOP("Clear Page"))) {
      m_page->clear();
    }
  }

  drawConditions();

  {
    ImGui::HBoxLayout layout("##event_page_image_movement_row", {ImGui::GetContentRegionAvail().x, 0}, 0.f);
    layout.addWidget();
    drawImage();
    drawAutonomousMovement(layout.addWidget(1.f));
  }
  {
    ImGui::HBoxLayout layout("##event_page_options_row", {ImGui::GetContentRegionAvail().x, 0}, 0.f);
    layout.addWidget();
    drawOptions();
    const float width = layout.addWidget(1.f);
    ImGui::VBoxLayout column("##event_page_priority_trigger_column", {width, 0});
    drawPriorityAndTrigger(width);
  }
}

void EVPage::drawConditions() {
  GroupBox conditionsGroup(trNOOP("Conditions"), "##event_page_conditions", {-FLT_MIN, 0});
  if (conditionsGroup.begin() && ImGui::BeginTable("##event_page_conditions_table", 2, ImGuiTableFlags_SizingFixedFit)) {
    ImGui::TableSetupColumn("##check", ImGuiTableColumnFlags_WidthFixed);
    ImGui::TableSetupColumn("##value", ImGuiTableColumnFlags_WidthStretch);
    auto& conditions = m_page->conditions();
    // A checkbox to turn the condition on and the control for its value next to it
    const auto row = [](const char* label, bool valid, const auto& setValid, const auto& drawValue) {
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      if (ImGui::Checkbox(label, &valid)) {
        setValid(valid);
      }
      ImGui::TableNextColumn();
      ImGui::BeginDisabled(!valid);
      ImGui::SetNextItemWidth(-FLT_MIN);
      drawValue(valid);
      ImGui::EndDisabled();
    };

    row(
        std::format("{}##event_page_switch1_selection_check", trNOOP("Switch")).c_str(), conditions.switch1Valid(), [&](bool v) { conditions.setSwitch1Valid(v); },
        [&](bool valid) {
          const std::string label = valid ? Database::instance()->switchNameOrId(conditions.switch1Id()) : "";
          if (ImGui::Button((label + "##event_page_switch1_selection_button").c_str(), {-FLT_MIN, 0})) {
            m_variableSwitchSelection = Switch1;
            m_variableSwitchPicker.emplace(VariableSwitchPicker::Type::Switch, Database::instance()->system->switches(), conditions.switch1Id());
            m_variableSwitchPicker->setOpen(true);
          }
        });
    row(
        std::format("{}##event_page_switch2_selection_check", trNOOP("Switch")).c_str(), conditions.switch2Valid(), [&](bool v) { conditions.setSwitch2Valid(v); },
        [&](bool valid) {
          const std::string label = valid ? Database::instance()->switchNameOrId(conditions.switch2Id()) : "";
          if (ImGui::Button((label + "##event_page_switch2_selection_button").c_str(), {-FLT_MIN, 0})) {
            m_variableSwitchSelection = Switch2;
            m_variableSwitchPicker.emplace(VariableSwitchPicker::Type::Switch, Database::instance()->system->switches(), conditions.switch2Id());
            m_variableSwitchPicker->setOpen(true);
          }
        });
    row(
        std::format("{}##event_page_variable_selection_check", trNOOP("Variable")).c_str(), conditions.variableValid(), [&](bool v) { conditions.setVariableValid(v); },
        [&](bool valid) {
          const std::string label = valid ? Database::instance()->variableNameOrId(conditions.variableId()) : "";
          if (ImGui::Button((label + "##event_page_variable_selection_button").c_str(), {-FLT_MIN, 0})) {
            m_variableSwitchSelection = Variable;
            m_variableSwitchPicker.emplace(VariableSwitchPicker::Type::Variable, Database::instance()->system->variables(), conditions.variableId());
            m_variableSwitchPicker->setOpen(true);
          }
        });
    // The value the variable has to be at least, on a row of its own under it. SpinInt lays out its buttons with
    // SameLine(), so it can't go in a stack layout, the ≥ goes in the checkbox column instead.
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::BeginDisabled(!conditions.variableValid());
    ImGui::AlignTextToFramePadding();
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize("≥").x);
    ImGui::TextUnformatted("≥");
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-FLT_MIN);
    int v = conditions.variableValue();
    if (ImGui::SpinInt("##event_page_variable_value_input_text", &v, 1, 100, conditions.variableValid() ? nullptr : "")) {
      conditions.setVariableValue(std::clamp(v, 0, 99999999));
    }
    ImGui::EndDisabled();
    row(
        trNOOP("Self Switch"), conditions.selfSwitchValid(), [&](bool v) { conditions.setSelfSwitchValid(v); },
        [&](bool valid) {
          const std::string sw = valid ? conditions.selfSwitchCh().data() : "";
          if (ImGui::BeginCombo("##event_page_self_switch_selection_combo", sw.c_str())) {
            for (int i = 0; i < 4; ++i) {
              std::string label = std::format("{}", static_cast<char>('A' + i));
              if (ImGui::Selectable(label.c_str(), !conditions.selfSwitchCh().compare(label))) {
                conditions.setSelfSwitchCh(label);
              }
            }
            ImGui::EndCombo();
          }
        });
    row(
        trNOOP("Item"), conditions.itemValid(), [&](bool v) { conditions.setItemValid(v); },
        [&](bool valid) {
          const auto* it = Database::instance()->items->item(conditions.itemId());
          const std::string item = valid && it != nullptr ? it->name() : "";
          if (ImGui::Button(std::format("{}##event_page_item_selection_button_text", item).c_str(), {-FLT_MIN, 0})) {
            m_itemPicker.emplace(Database::instance()->items->items(), conditions.itemId());
            m_itemPicker->setOpen(true);
          }
        });
    row(
        trNOOP("Actor"), conditions.actorValid(), [&](bool v) { conditions.setActorValid(v); },
        [&](bool valid) {
          const auto* ac = Database::instance()->actors->actor(conditions.actorId());
          const std::string actor = valid && ac != nullptr ? ac->name() : "";
          if (ImGui::Button(std::format("{}##event_page_actor_selection_button_text", actor).c_str(), {-FLT_MIN, 0})) {
            m_actorPicker.emplace(Database::instance()->actors->actorList(), conditions.actorId());
            m_actorPicker->setOpen(true);
          }
        });
    ImGui::EndTable();
  }
  conditionsGroup.end();
}

void EVPage::drawImage() {
  GroupBox imageGroup(trNOOP("Image"), "##event_page_image", {0, 0});
  if (imageGroup.begin()) {
    if (ImGui::ImageButton("##event_image", m_actorButton->get(), static_cast<ImVec2>(m_actorButton->size()))) {
      if (m_page->image().tileId() > 0) {
        m_characterPicker.setTileId(m_page->image().tileId());
      } else {
        m_characterPicker.setCharacterInfo(m_page->image().characterName(), m_page->image().characterIndex(), m_page->image().pattern(), m_page->image().direction());
      }
      m_characterPicker.setOpen(true);
    }
  }
  imageGroup.end();
}

void EVPage::drawAutonomousMovement(const float width) {
  GroupBox movementGroup(trNOOP("Autonomous Movement"), "##event_page_autonomous_movement", {width > 0.f ? width : -FLT_MIN, 0});
  if (movementGroup.begin()) {
    ImGui::FormLayout form("##event_page_autonomous_movement_form");
    form.addRow(trNOOP("Type"));
    if (ImGui::BeginCombo("##event_page_auto_movement_type_combo", DecodeEnumName(m_page->moveType()).c_str())) {
      for (auto v : magic_enum::enum_values<MoveType>()) {
        if (ImGui::Selectable(DecodeEnumName(v).c_str(), v == m_page->moveType())) {
          m_page->setMoveType(v);
        }
      }
      ImGui::EndCombo();
    }

    form.addRow("##route");
    ImGui::BeginDisabled(m_page->moveType() != MoveType::Custom);
    if (ImGui::Button(trNOOP("Route..."), {-FLT_MIN, 0})) {
      if (!m_routeDialog) {
        m_routeDialog.emplace(DecodeEnumName(EventCode::Set_Movement_Route), m_page);
      }
      m_routeDialog->setOpen(true);
      m_routeDialog->setPage(m_page);
      m_routeDialog->setEvent(m_parent ? m_parent->event() : nullptr);
    }
    ImGui::EndDisabled();

    form.addRow(trNOOP("Speed"));
    if (ImGui::BeginCombo("##event_page_auto_movement_speed_combo", std::format("{}: {}", static_cast<int>(m_page->moveSpeed()) + 1, DecodeEnumName(m_page->moveSpeed())).c_str())) {
      for (auto v : magic_enum::enum_values<MovementSpeed>()) {
        std::string label = std::format("{}: {}", static_cast<int>(v) + 1, DecodeEnumName(v));
        if (ImGui::Selectable(label.c_str(), v == m_page->moveSpeed())) {
          m_page->setMoveSpeed(v);
        }
      }
      ImGui::EndCombo();
    }

    form.addRow(trNOOP("Freq"));
    if (ImGui::BeginCombo("##event_page_auto_movement_freq_combo", std::format("{}: {}", static_cast<int>(m_page->moveFrequency()) + 1, DecodeEnumName(m_page->moveFrequency())).c_str())) {
      for (auto v : magic_enum::enum_values<MovementFrequency>()) {
        std::string label = std::format("{}: {}", static_cast<int>(v) + 1, DecodeEnumName(v));
        if (ImGui::Selectable(label.c_str(), v == m_page->moveFrequency())) {
          m_page->setMoveFrequency(v);
        }
      }
      ImGui::EndCombo();
    }
  }
  movementGroup.end();
}

void EVPage::drawOptions() {
  GroupBox optionsGroup(trNOOP("Options"), "##event_page_options", {0, 0});
  if (optionsGroup.begin()) {
    bool v = m_page->walkAnime();
    if (ImGui::Checkbox(trNOOP("Walking"), &v)) {
      m_page->setWalkAnime(v);
    }
    v = m_page->stepAnime();
    if (ImGui::Checkbox(trNOOP("Stepping"), &v)) {
      m_page->setStepAnime(v);
    }
    v = m_page->directionFix();
    if (ImGui::Checkbox(trNOOP("Direction Fix"), &v)) {
      m_page->setDirectionFix(v);
    }
    v = m_page->through();
    if (ImGui::Checkbox(trNOOP("Through"), &v)) {
      m_page->setThrough(v);
    }
  }
  optionsGroup.end();
}

void EVPage::drawPriorityAndTrigger(const float width) {
  const ImVec2 size{width > 0.f ? width : -FLT_MIN, 0};
  GroupBox priorityGroup(trNOOP("Priority"), "##event_page_priority", size);
  if (priorityGroup.begin()) {
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::BeginCombo("##event_page_auto_priority_type_combo", DecodeEnumName(m_page->priorityType()).c_str())) {
      for (auto v : magic_enum::enum_values<EventPriority>()) {
        if (ImGui::Selectable(DecodeEnumName(v).c_str(), v == m_page->priorityType())) {
          m_page->setPriorityType(v);
        }
      }
      ImGui::EndCombo();
    }
  }
  priorityGroup.end();

  GroupBox triggerGroup(trNOOP("Trigger"), "##event_page_trigger", size);
  if (triggerGroup.begin()) {
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::BeginCombo("##event_page_auto_trigger_type_combo", DecodeEnumName(m_page->trigger()).c_str())) {
      for (auto v : magic_enum::enum_values<EventTriggerType>()) {
        if (ImGui::Selectable(DecodeEnumName(v).c_str(), v == m_page->trigger())) {
          m_page->setTrigger(v);
        }
      }
      ImGui::EndCombo();
    }
  }
  triggerGroup.end();
}

void EVPage::clearPage() const { m_page->clear(); }

void EVPage::pagePointerInvalidated() {
  m_commandEditor.setCommands(&m_page->list());
  m_actorButton->clear();
}

IPageEditor* IPageEditor::create(EventPage* page) { return new EVPage(page); }
