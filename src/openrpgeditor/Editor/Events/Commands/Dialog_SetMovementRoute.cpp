#include "Editor/Events/Commands/Dialog_SetMovementRoute.hpp"
#include "Database/CommandParser.hpp"
#include "Database/Database.hpp"
#include "Database/EventCommands/MovementRoute/DirectionFixOFF.hpp"
#include "Database/EventCommands/MovementRoute/DirectionFixON.hpp"
#include "Database/EventCommands/MovementRoute/Move1StepBackward.hpp"
#include "Database/EventCommands/MovementRoute/Move1StepForward.hpp"
#include "Database/EventCommands/MovementRoute/MoveAtRandom.hpp"
#include "Database/EventCommands/MovementRoute/MoveAwayFromPlayer.hpp"
#include "Database/EventCommands/MovementRoute/MoveDown.hpp"
#include "Database/EventCommands/MovementRoute/MoveLeft.hpp"
#include "Database/EventCommands/MovementRoute/MoveLowerLeft.hpp"
#include "Database/EventCommands/MovementRoute/MoveLowerRight.hpp"
#include "Database/EventCommands/MovementRoute/MoveRight.hpp"
#include "Database/EventCommands/MovementRoute/MoveTowardPlayer.hpp"
#include "Database/EventCommands/MovementRoute/MoveUp.hpp"
#include "Database/EventCommands/MovementRoute/MoveUpperLeft.hpp"
#include "Database/EventCommands/MovementRoute/MoveUpperRight.hpp"
#include "Database/EventCommands/MovementRoute/PlaySE.hpp"
#include "Database/EventCommands/MovementRoute/SteppingAnimationOFF.hpp"
#include "Database/EventCommands/MovementRoute/SteppingAnimationON.hpp"
#include "Database/EventCommands/MovementRoute/ThroughOFF.hpp"
#include "Database/EventCommands/MovementRoute/ThroughON.hpp"
#include "Database/EventCommands/MovementRoute/TransparentOFF.hpp"
#include "Database/EventCommands/MovementRoute/TransparentON.hpp"
#include "Database/EventCommands/MovementRoute/Turn180Deg.hpp"
#include "Database/EventCommands/MovementRoute/Turn90DegLeft.hpp"
#include "Database/EventCommands/MovementRoute/Turn90DegLeftOrRight.hpp"
#include "Database/EventCommands/MovementRoute/Turn90DegRight.hpp"
#include "Database/EventCommands/MovementRoute/TurnAtRandom.hpp"
#include "Database/EventCommands/MovementRoute/TurnAwayFromPlayer.hpp"
#include "Database/EventCommands/MovementRoute/TurnDown.hpp"
#include "Database/EventCommands/MovementRoute/TurnLeft.hpp"
#include "Database/EventCommands/MovementRoute/TurnRight.hpp"
#include "Database/EventCommands/MovementRoute/TurnTowardPlayer.hpp"
#include "Database/EventCommands/MovementRoute/TurnUp.hpp"
#include "Database/EventCommands/MovementRoute/WalkingAnimationOFF.hpp"
#include "Database/EventCommands/MovementRoute/WalkingAnimationON.hpp"
#include "Editor/Events/Commands/MovementRoute/Dialog_MovementChangeBlendMode.hpp"
#include "Editor/Events/Commands/MovementRoute/Dialog_MovementChangeFrequency.hpp"
#include "Editor/Events/Commands/MovementRoute/Dialog_MovementChangeImage.hpp"
#include "Editor/Events/Commands/MovementRoute/Dialog_MovementChangeOpacity.hpp"
#include "Editor/Events/Commands/MovementRoute/Dialog_MovementChangeSpeed.hpp"
#include "Editor/Events/Commands/MovementRoute/Dialog_MovementJump.hpp"
#include "Editor/Events/Commands/MovementRoute/Dialog_MovementPlaySE.hpp"
#include "Editor/Events/Commands/MovementRoute/Dialog_MovementScript.hpp"
#include "Editor/Events/Commands/MovementRoute/Dialog_MovementSwitchOFF.hpp"
#include "Editor/Events/Commands/MovementRoute/Dialog_MovementSwitchON.hpp"
#include "Editor/Events/Commands/MovementRoute/Dialog_MovementWait.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"
#include "imgui.h"

#include <clip.h>

#include <algorithm>
#include <format>
#include <tuple>

static clip::format OREMovementCommand = -1;
void Dialog_SetMovementRoute::setRoute(const MovementRoute& route) {
  m_editRoute = route.clone();
  if (m_editRoute.list().empty() || m_editRoute.list().back()->code() != EventCode::Event_Dummy) {
    m_editRoute.addCommand(std::make_shared<EventDummy>(), static_cast<int>(m_editRoute.list().size()));
  }
  m_selected = 0;
  m_selectedEnd = -1;
  m_history.reset(stateKey(), currentState());
}

std::string Dialog_SetMovementRoute::stateKey() const {
  nlohmann::ordered_json steps;
  CommandParser::serialize(steps, m_editRoute.list(), true);
  const auto& start = m_preview.startOverride();
  return std::format("{}|{}|{}|{}|{}|{}", steps.dump(), m_editRoute.repeat(), m_editRoute.skippable(), m_editRoute.wait(), m_character,
                     start ? std::format("{},{}", start->x(), start->y()) : std::string{"-"});
}

Dialog_SetMovementRoute::EditState Dialog_SetMovementRoute::currentState() const {
  // Copies of the steps, as they're edited in place
  return {m_editRoute.clone(), m_character, m_preview.startOverride(), m_selected, m_selectedEnd};
}

void Dialog_SetMovementRoute::restore(const EditState& state) {
  m_editRoute = state.route.clone();
  m_character = state.character;
  m_preview.setStartOverride(state.start);
  const int last = static_cast<int>(m_editRoute.list().size()) - 1;
  m_selected = std::clamp(state.selected, 0, std::max(last, 0));
  m_selectedEnd = state.selectedEnd > m_selected && state.selectedEnd <= last ? state.selectedEnd : -1;
}

void Dialog_SetMovementRoute::recordHistory() {
  if (m_history.record(stateKey(), currentState())) {
    return;
  }
  // The selection isn't a change to undo, but undoing one goes back to what was selected just before it
  if (EditState* state = m_history.current()) {
    state->selected = m_selected;
    state->selectedEnd = m_selectedEnd;
  }
}

void Dialog_SetMovementRoute::undo() {
  if (const EditState* state = m_history.undo()) {
    restore(*state);
  }
}

void Dialog_SetMovementRoute::redo() {
  if (const EditState* state = m_history.redo()) {
    restore(*state);
  }
}

void Dialog_SetMovementRoute::drawButtonBoxAddons(ImGui::HBoxLayout& layout) {
  // Not while a step's own dialog is open, as it edits a step undoing could take away
  const bool editingStep = m_movementRouteDialog != nullptr;
  layout.addWidget();
  ImGui::BeginDisabled(editingStep || !m_history.canUndo());
  if (ImGui::Button(trNOOP("Undo"))) {
    undo();
  }
  ImGui::SetItemTooltip("%s", trNOOP("Ctrl+Z"));
  ImGui::EndDisabled();
  layout.addWidget();
  ImGui::BeginDisabled(editingStep || !m_history.canRedo());
  if (ImGui::Button(trNOOP("Redo"))) {
    redo();
  }
  ImGui::SetItemTooltip("%s", trNOOP("Ctrl+Shift+Z or Ctrl+Y"));
  ImGui::EndDisabled();
}

void Dialog_SetMovementRoute::drawPickers() {
  if (!m_movementRouteDialog) {
    return;
  }
  if (const auto [closed, confirmed] = m_movementRouteDialog->draw(); closed) {
    if (confirmed) {
      if (m_isNewEntry) {
        m_selected = m_route->addCommand(m_movementRouteDialog->getCommand(), m_selected);
      } else {
        m_route->list().at(m_selected) = m_movementRouteDialog->getCommand();
        m_route->list().touch();
      }
    }
    m_isNewEntry = true;
    m_movementRouteDialog.reset();
  }
}

void Dialog_SetMovementRoute::save() {
  if (m_isEventRoute) {
    m_page->setMoveRoute(m_editRoute);
  } else {
    m_command->character = m_character;
    m_command->route = m_editRoute;
  }
}

void Dialog_SetMovementRoute::drawContents() {
  // What changed last frame, by the buttons, the steps' dialogs, the keys or the preview, is a step to undo
  recordHistory();
  // While the dialog has focus these are its own, rather than the editor's, which undo changes to the project
  if (!m_movementRouteDialog) {
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z, ImGuiInputFlags_RouteFocused | ImGuiInputFlags_Repeat)) {
      undo();
    }
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z, ImGuiInputFlags_RouteFocused | ImGuiInputFlags_Repeat) ||
        ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Y, ImGuiInputFlags_RouteFocused | ImGuiInputFlags_Repeat)) {
      redo();
    }
  }

  // Everything but the buttons, which are below it
  const float buttonBoxHeight = ImGui::GetFrameHeightWithSpacing() + ImGui::GetScaledValue(1.5f) + ImGui::GetStyle().ItemSpacing.y;
  ImGui::BeginChild("##movementroute_top_child", {0, std::max(0.f, ImGui::GetContentRegionAvail().y - buttonBoxHeight)});
  {
    m_hasFocus = ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows | ImGuiFocusedFlags_NoPopupHierarchy);
    const auto calc = ImGui::CalcTextSize("#######################");
    ImGui::BeginChild("##movementroute_inner_left_child", ImVec2{calc.x, 0}, ImGuiChildFlags_ResizeX | ImGuiChildFlags_Borders);
    {
      ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - ImGui::GetStyle().FramePadding.x);
      ImGui::BeginDisabled(m_isEventRoute);
      if (ImGui::BeginCombo("##showroute_character", m_isEventRoute ? "" : Database::instance()->eventNameOrId(m_character).c_str())) {

        if (ImGui::Selectable(trNOOP("Player"), m_character == -1)) {
          m_character = -1;
          ImGui::SetItemDefaultFocus();
        }
        if (ImGui::Selectable(trNOOP("This Event"), m_character == 0)) {
          m_character = 0;
          ImGui::SetItemDefaultFocus();
        }

        // The map's events are only there with a map open
        MapInfo* mapInfo = Database::instance()->mapInfos->currentMap();
        Map* currentMap = mapInfo ? mapInfo->map() : nullptr;
        static const std::vector<std::optional<Event>> NoEvents;
        for (const auto& dataSource : currentMap ? currentMap->events() : NoEvents) {
          if (!dataSource)
            continue;

          bool is_selected = m_character == dataSource->id();
          if (ImGui::Selectable(Database::instance()->instance()->eventNameOrId(dataSource->id()).c_str(), is_selected)) {
            m_character = dataSource->id();
            if (is_selected)
              ImGui::SetItemDefaultFocus();
          }
        }
        ImGui::EndCombo();
      }
      ImGui::EndDisabled();

      if (ImGui::BeginTable("##route_commands", 1, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY,
                            {ImGui::GetContentRegionAvail().x - ImGui::GetStyle().FramePadding.x, (calc.y + ImGui::GetStyle().ItemSpacing.y) * 16})) {
        ImGui::TableSetupScrollFreeze(1, 0);
        ImGui::TableSetupColumn(trNOOP("Step"));
        ImGui::TableNextRow();
        ImGui::TableNextColumn();

        for (int n = 0; n < m_route->list().size(); n++) {
          ImGui::TableNextColumn();
          const bool isSelected = m_selected == n || (m_selectedEnd != -1 && n > m_selected && n <= m_selectedEnd);
          if (m_scrollToSelected && n == m_selected) {
            ImGui::SetScrollHereY();
            m_scrollToSelected = false;
          }
          char text[4096];
          sprintf(text, "%s##cmd%i", m_route->list().at(n)->stringRep(*Database::instance()).c_str(), n);
          if (ImGui::SelectableWithBorder(text, isSelected, ImGuiSelectableFlags_AllowOverlap | ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick)) {
            if (ImGui::GetMouseClickedCount(ImGuiMouseButton_Left) >= 2) {
              if (m_route->list().at(m_selected)->code() == EventCode::Jump) {
                m_isNewEntry = false;
                auto movementCmd = std::dynamic_pointer_cast<MovementJumpCommand>(m_route->list().at(m_selected));
                m_movementRouteDialog = std::make_shared<Dialog_MovementJump>(trNOOP("Jump"), movementCmd);
                m_movementRouteDialog->setOpen(true);
              }
              if (m_route->list().at(m_selected)->code() == EventCode::Wait_del_Movement) {
                m_isNewEntry = false;
                auto movementCmd = std::dynamic_pointer_cast<MovementWaitCommand>(m_route->list().at(m_selected));
                m_movementRouteDialog = std::make_shared<Dialog_MovementWait>(trNOOP("Wait"), movementCmd);
                m_movementRouteDialog->setOpen(true);
              }
              if (m_route->list().at(m_selected)->code() == EventCode::Switch_ON) {
                m_isNewEntry = false;
                auto movementCmd = std::dynamic_pointer_cast<MovementSwitchONCommand>(m_route->list().at(m_selected));
                m_movementRouteDialog = std::make_shared<Dialog_MovementSwitchON>(trNOOP("Switch ON"), movementCmd);
                m_movementRouteDialog->setOpen(true);
              }
              if (m_route->list().at(m_selected)->code() == EventCode::Switch_OFF) {
                m_isNewEntry = false;
                auto movementCmd = std::dynamic_pointer_cast<MovementSwitchOFFCommand>(m_route->list().at(m_selected));
                m_movementRouteDialog = std::make_shared<Dialog_MovementSwitchOFF>(trNOOP("Switch OFF"), movementCmd);
                m_movementRouteDialog->setOpen(true);
              }
              if (m_route->list().at(m_selected)->code() == EventCode::Speed) {
                m_isNewEntry = false;
                auto movementCmd = std::dynamic_pointer_cast<MovementSpeedCommand>(m_route->list().at(m_selected));
                m_movementRouteDialog = std::make_shared<Dialog_MovementChangeSpeed>(trNOOP("Change Speed"), movementCmd);
                m_movementRouteDialog->setOpen(true);
              }
              if (m_route->list().at(m_selected)->code() == EventCode::Frequency) {
                m_isNewEntry = false;
                auto movementCmd = std::dynamic_pointer_cast<MovementFrequencyCommand>(m_route->list().at(m_selected));
                m_movementRouteDialog = std::make_shared<Dialog_MovementChangeFrequency>(trNOOP("Change Frequency"), movementCmd);
                m_movementRouteDialog->setOpen(true);
              }
              if (m_route->list().at(m_selected)->code() == EventCode::Change_Image) {
                m_isNewEntry = false;
                auto movementCmd = std::dynamic_pointer_cast<MovementChangeImageCommand>(m_route->list().at(m_selected));
                m_movementRouteDialog = std::make_shared<Dialog_MovementChangeImage>(trNOOP("Image"), movementCmd);
                m_movementRouteDialog->setOpen(true);
              }
              if (m_route->list().at(m_selected)->code() == EventCode::Change_Opacity) {
                m_isNewEntry = false;
                auto movementCmd = std::dynamic_pointer_cast<MovementChangeOpacityCommand>(m_route->list().at(m_selected));
                m_movementRouteDialog = std::make_shared<Dialog_MovementChangeOpacity>(trNOOP("Opacity"), movementCmd);
                m_movementRouteDialog->setOpen(true);
              }
              if (m_route->list().at(m_selected)->code() == EventCode::Change_Blend_Mode) {
                m_isNewEntry = false;
                auto movementCmd = std::dynamic_pointer_cast<MovementChangeBlendModeCommand>(m_route->list().at(m_selected));
                m_movementRouteDialog = std::make_shared<Dialog_MovementChangeBlendMode>(trNOOP("Blend"), movementCmd);
                m_movementRouteDialog->setOpen(true);
              }
              if (m_route->list().at(m_selected)->code() == EventCode::Play_SE_del_Movement) {
                m_isNewEntry = false;
                auto movementCmd = std::dynamic_pointer_cast<MovementPlaySECommand>(m_route->list().at(m_selected));
                m_movementRouteDialog = std::make_shared<Dialog_MovementPlaySE>(trNOOP("Play SE"), movementCmd);
                m_movementRouteDialog->setOpen(true);
              }
              if (m_route->list().at(m_selected)->code() == EventCode::Script_del_Movement) {
                m_isNewEntry = false;
                auto movementCmd = std::dynamic_pointer_cast<MovementScriptCommand>(m_route->list().at(m_selected));
                m_movementRouteDialog = std::make_shared<Dialog_MovementScript>(trNOOP("Script"), movementCmd);
                m_movementRouteDialog->setOpen(true);
              }
            }

            if (!ImGui::IsKeyDown(ImGuiKey_LeftShift) && !ImGui::IsKeyDown(ImGuiKey_RightShift)) {
              m_selected = n;
            }

            if (isSelected)
              ImGui::SetItemDefaultFocus();

            if (ImGui::IsKeyDown(ImGuiKey_LeftShift) || ImGui::IsKeyDown(ImGuiKey_RightShift)) {
              if (m_selected == -1) {
                m_selected = n;
              }
              if (n < m_selected) {
                // m_selected = n;
                if (m_selectedEnd == -1) {
                  m_selectedEnd = m_selected;
                  m_selected = n;
                } else {
                  m_selected = n;
                }
              } else {
                m_selectedEnd = n;
                // m_selected = m_selected;
              }
            } else {
              m_selectedEnd = -1;
            }
          }
        }
        ImGui::EndTable();
      }
      handleClipboardInteraction();
      if (ImGui::IsKeyPressed((ImGuiKey_Delete)) && m_hasFocus && m_selected >= 0 && m_selected < static_cast<int>(m_route->list().size())) {
        if (m_route->list().at(m_selected)->code() != EventCode::Event_Dummy) {
          int start = m_selected;
          // int end = m_selectedEnd == -1 ? m_selected + 1 : m_selectedEnd + 1;
          m_route->list().erase(m_route->list().begin() + start, m_route->list().begin() + (start + 1));
        }
      }
      ImGui::TextUnformatted(trNOOP("Options"));
      bool tmp = m_route->repeat();
      if (ImGui::Checkbox(trNOOP("Repeat Movements"), &tmp)) {
        m_route->setRepeat(tmp);
      }
      tmp = m_route->skippable();
      if (ImGui::Checkbox(trNOOP("Skip If Cannot Move"), &tmp)) {
        m_route->setSkippable(tmp);
      }
      tmp = m_route->wait();
      ImGui::BeginDisabled(m_isEventRoute);
      if (ImGui::Checkbox(trNOOP("Wait for Completion"), &tmp)) {
        m_route->setWait(tmp);
      }
      ImGui::EndDisabled();
    }
    ImGui::EndChild();
    ImGui::SameLine();
    // The commands in three columns of buttons as wide as their longest label, and the preview beside them
    const ImGuiStyle& style = ImGui::GetStyle();
    const float commandsWidth = (ImGui::CalcTextSize(trNOOP("Turn 90° Right or Left")).x + style.FramePadding.x * 3 + style.ItemSpacing.x) * 3 + style.WindowPadding.x * 2;
    ImGui::BeginChild("##movementroute_inner_right_child", {commandsWidth, 0});
    {
      ImGui::SeparatorText("Movement Commands");
      ImGui::BeginGroup();
      {
        if (ImGui::Button(trNOOP("Move Down"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementMoveDownCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("Move Left"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementMoveLeftCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("Move Right"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementMoveRightCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("Move Up"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementMoveUpCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("Move Lower Left"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementMoveLowerLeftCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("Move Lower Right"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementMoveLowerRightCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("Move Upper Left"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementMoveUpperLeftCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("Move Upper Right"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementMoveUpperRightCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("Move at Random"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementMoveAtRandomCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("Move toward Player"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementMoveTowardPlayerCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("Move away from Player"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementMoveAwayFromPlayerCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("1 Step Forward"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementMove1StepForwardCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("1 Step Backward"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementMove1StepBackwardCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("Jump..."), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_movementRouteDialog = std::make_shared<Dialog_MovementJump>(trNOOP("Jump"));
          m_movementRouteDialog->setOpen(true);
        }
        if (ImGui::Button(trNOOP("Wait..."), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_movementRouteDialog = std::make_shared<Dialog_MovementWait>(trNOOP("Wait"));
          m_movementRouteDialog->setOpen(true);
        }
      }
      ImGui::EndGroup();
      ImGui::SameLine();
      ImGui::BeginGroup();
      {
        if (ImGui::Button(trNOOP("Turn Down"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementTurnDownCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("Turn Left"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementTurnLeftCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("Turn Right"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementTurnRightCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("Turn Up"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementTurnUpCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("Turn 90° Right"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementTurn90DegRightCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("Turn 90° Left"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementTurn90DegLeftCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("Turn 180°"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementTurn180DegCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("Turn 90° Right or Left"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementTurn90DegLeftOrRightCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("Turn at Random"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementTurnAtRandomCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("Turn toward Player"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementTurnTowardPlayerCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("Turn away from Player"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementTurnAwayFromPlayerCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("Switch ON..."), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_movementRouteDialog = std::make_shared<Dialog_MovementSwitchON>(trNOOP("Switch ON"));
          m_movementRouteDialog->setOpen(true);
        }
        if (ImGui::Button(trNOOP("Switch OFF..."), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_movementRouteDialog = std::make_shared<Dialog_MovementSwitchOFF>(trNOOP("Switch OFF"));
          m_movementRouteDialog->setOpen(true);
        }
        if (ImGui::Button(trNOOP("Change Speed..."), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_movementRouteDialog = std::make_shared<Dialog_MovementChangeSpeed>(trNOOP("Change Speed"));
          m_movementRouteDialog->setOpen(true);
        }
        if (ImGui::Button(trNOOP("Change Frequency..."), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_movementRouteDialog = std::make_shared<Dialog_MovementChangeFrequency>(trNOOP("Change Frequency"));
          m_movementRouteDialog->setOpen(true);
        }
        ImGui::EndGroup();
      }
      ImGui::SameLine();
      ImGui::BeginGroup();
      {
        if (ImGui::Button(trNOOP("Walking Animation ON"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementWalkingAnimationONCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("Walking Animation OFF"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementWalkingAnimationOFFCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("Stepping Animation ON"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementSteppingAnimationONCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("Stepping Animation OFF"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementSteppingAnimationOFFCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("Direction Fix ON"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementDirectionFixONCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("Direction Fix OFF"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementDirectionFixOFFCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("Through ON"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementThroughONCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("Through OFF"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementThroughOFFCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("Transparent ON"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementTransparentONCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("Transparent OFF"), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_selected = m_route->addCommand(std::make_shared<MovementTransparentOFFCommand>(), m_selected);
        }
        if (ImGui::Button(trNOOP("Change Image..."), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_movementRouteDialog = std::make_shared<Dialog_MovementChangeImage>(trNOOP("Image"));
          m_movementRouteDialog->setOpen(true);
        }
        if (ImGui::Button(trNOOP("Change Opacity..."), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_movementRouteDialog = std::make_shared<Dialog_MovementChangeOpacity>(trNOOP("Opacity"));
          m_movementRouteDialog->setOpen(true);
        }
        if (ImGui::Button(trNOOP("Change Blend Mode..."), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_movementRouteDialog = std::make_shared<Dialog_MovementChangeBlendMode>(trNOOP("Blend"));
          m_movementRouteDialog->setOpen(true);
        }
        if (ImGui::Button(trNOOP("Play SE..."), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_movementRouteDialog = std::make_shared<Dialog_MovementPlaySE>(trNOOP("Play SE"));
          m_movementRouteDialog->setOpen(true);
        }
        if (ImGui::Button(trNOOP("Script..."), ImVec2{(ImGui::GetContentRegionMax().x / 3) - ImGui::GetStyle().FramePadding.x, 0})) {
          m_movementRouteDialog = std::make_shared<Dialog_MovementScript>(trNOOP("Script"));
          m_movementRouteDialog->setOpen(true);
        }
        ImGui::EndGroup();
      }
    }
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("##movementroute_preview_child", {0, 0}, ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar);
    {
      ImGui::SeparatorText(trNOOP("Preview"));
      const auto* mapInfo = Database::instance()->mapInfos->currentMap();
      const Map* map = mapInfo ? mapInfo->map() : nullptr;
      m_preview.setMap(map);
      if (map) {
        m_preview.setCharacter(previewCharacter(*map));
      }
      // Clicking a tile adds the moves there where the selected step is, as the command buttons do, and clicking a step
      // selects it as clicking it in the list does
      const auto preview = m_preview.draw(ImGui::GetContentRegionAvail(), *m_route, m_selected, m_selectedEnd, m_selected);
      for (const auto& command : preview.added) {
        m_selected = m_route->addCommand(command, m_selected);
      }
      if (preview.selectStep) {
        selectStep(*preview.selectStep, preview.extendSelection);
      }
    }
    ImGui::EndChild();
  }
  ImGui::EndChild();
}

void Dialog_SetMovementRoute::handleClipboardInteraction() {
  if (!m_hasFocus) {
    return;
  }
  if (OREMovementCommand == -1) {
    OREMovementCommand = clip::register_format("application/ore-MovementCommand");
  }
  if (ImGui::IsKeyPressed(ImGuiKey_V) && (ImGui::IsKeyDown(ImGuiKey_LeftCtrl) || ImGui::IsKeyDown(ImGuiKey_RightCtrl))) {

    clip::lock l;
    if (l.is_convertible(OREMovementCommand)) {
      auto len = l.get_data_length(OREMovementCommand);
      std::string cmd;
      cmd.resize(len);
      if (l.get_data(OREMovementCommand, cmd.data(), len)) {
        nlohmann::ordered_json cmdJson = nlohmann::ordered_json::parse(cmd);
        CommandParser parser;
        auto commands = parser.parse(cmdJson);
        int curIndent = m_selected > 0 ? *m_route->list().at(m_selected)->indent() : 0;
        int nestedCount = 0;

        for (auto& command : commands) {
          if (!command->indent()) {
            command->setIndent(0);
          }

          command->setIndent(curIndent);
        }
        m_route->list().insert(m_route->list().begin() + m_selected, commands.begin(), commands.end());
      }
    }

  } else if (ImGui::IsKeyPressed(ImGuiKey_C) && (ImGui::IsKeyDown(ImGuiKey_LeftCtrl) || ImGui::IsKeyDown(ImGuiKey_RightCtrl))) {
    clip::lock l;
    int start = m_selected;
    int end = m_selectedEnd == -1 ? m_selected + 1 : m_selectedEnd + 1;
    if (m_route->list().at(end - 1)->code() == EventCode::Event_Dummy) {
      end -= 1; // We don't want to copy or cut a dummy
    }
    TrackedVector<std::shared_ptr<IEventCommand>> commands(m_route->list().begin() + start, m_route->list().begin() + end);
    nlohmann::ordered_json cmdJson;
    CommandParser::serialize(cmdJson, commands);
    auto v = cmdJson.dump();
    l.set_data(OREMovementCommand, v.data(), v.size());
  } else if (ImGui::IsKeyPressed(ImGuiKey_X) && (ImGui::IsKeyDown(ImGuiKey_LeftCtrl) || ImGui::IsKeyDown(ImGuiKey_RightCtrl))) {
    if (m_route->list().at(m_selected)->code() != EventCode::Event_Dummy) {
      clip::lock l;
      int start = m_selected;
      int end = m_selectedEnd == -1 ? m_selected + 1 : m_selectedEnd + 1;
      if (m_route->list().at(end - 1)->code() == EventCode::Event_Dummy) {
        end -= 1; // We don't want to copy or cut a dummy
      }
      TrackedVector<std::shared_ptr<IEventCommand>> commands(m_route->list().begin() + start, m_route->list().begin() + end);
      nlohmann::ordered_json cmdJson;
      CommandParser::serialize(cmdJson, commands);
      auto v = cmdJson.dump();
      l.set_data(OREMovementCommand, v.data(), v.size());
      m_route->list().erase(m_route->list().begin() + start, m_route->list().begin() + end);
    }
  }
}
void Dialog_SetMovementRoute::selectStep(const int step, const bool extend) {
  // As clicking it in the list does: on its own, or with Shift from what's selected to it
  if (!extend || m_selected < 0) {
    m_selected = step;
    m_selectedEnd = -1;
  } else if (step < m_selected) {
    if (m_selectedEnd == -1) {
      m_selectedEnd = m_selected;
    }
    m_selected = step;
  } else {
    m_selectedEnd = step > m_selected ? step : -1;
  }
  m_scrollToSelected = true;
}

MovementRoutePreview::Character Dialog_SetMovementRoute::previewCharacter(const Map& map) const {
  MovementRoutePreview::Character character;
  character.position = {map.width() / 2, map.height() / 2};
  character.positionKnown = false;

  // Steps toward or away from the player go by where the game starts them, if that's this map
  const auto& system = Database::instance()->system;
  const bool playerStartsHere = system && system->startMapId() == Database::instance()->mapInfos->currentMap()->id();
  if (playerStartsHere) {
    character.playerPosition = Point{system->startX(), system->startY()};
  }

  const auto fromEvent = [&](const Event& event) {
    character.position = {event.x(), event.y()};
    character.positionKnown = true;
    character.eventId = event.id();
    // The page the route is on, or the event's first
    const EventPage* page = m_page ? m_page : event.pageCount() > 0 ? event.page(0) : nullptr;
    if (page) {
      character.direction = page->image().direction();
      character.characterName = page->image().characterName();
      character.characterIndex = page->image().characterIndex();
      character.speed = static_cast<int>(page->moveSpeed());
    }
  };

  const int who = m_isEventRoute ? 0 : m_character;
  if (who == -1) {
    // The player starts where the game does if that's this map, and looks like the party's leader
    if (playerStartsHere) {
      character.position = {system->startX(), system->startY()};
      character.positionKnown = true;
    }
    if (system && !system->partyMembers().empty()) {
      if (const auto* actor = Database::instance()->actors->actor(system->partyMembers().front())) {
        character.characterName = actor->characterName();
        character.characterIndex = actor->characterIndex();
      }
    }
  } else if (who == 0) {
    if (m_event) {
      fromEvent(*m_event);
    }
  } else if (const Event* event = const_cast<Map&>(map).event(who)) {
    fromEvent(*event);
  }
  return character;
}
