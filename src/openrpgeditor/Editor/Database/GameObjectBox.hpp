#pragma once

#include "Database/Database.hpp"
#include "Editor/Widgets/ObjectPicker.hpp"
#include "Editor/Widgets/VariableSwitchPicker.hpp"
#include "Editor/Widgets/ImGuiExt/ImGuiUtils.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <format>
#include <optional>
#include <string>

/**
 * Where a GameObjectBox gets its objects and their names from, one specialization per picker.
 */
template <typename Picker>
struct GameObjectData;

// clang-format off
template <> struct GameObjectData<ActorPicker> {
  static auto& list() { return Database::instance()->actors->actorList(); }
  static std::string nameAndId(const int id) { return Database::instance()->actorNameAndId(id); }
};
template <> struct GameObjectData<ClassPicker> {
  static auto& list() { return Database::instance()->classes->classes(); }
  static std::string nameAndId(const int id) { return Database::instance()->classNameAndId(id); }
};
template <> struct GameObjectData<SkillPicker> {
  static auto& list() { return Database::instance()->skills->skills(); }
  static std::string nameAndId(const int id) { return Database::instance()->skillNameAndId(id); }
};
template <> struct GameObjectData<ItemPicker> {
  static auto& list() { return Database::instance()->items->items(); }
  static std::string nameAndId(const int id) { return Database::instance()->itemNameAndId(id); }
};
template <> struct GameObjectData<WeaponPicker> {
  static auto& list() { return Database::instance()->weapons->weaponList(); }
  static std::string nameAndId(const int id) { return Database::instance()->weaponNameAndId(id); }
};
template <> struct GameObjectData<ArmorPicker> {
  static auto& list() { return Database::instance()->armors->armorList(); }
  static std::string nameAndId(const int id) { return Database::instance()->armorNameAndId(id); }
};
template <> struct GameObjectData<EnemyPicker> {
  static auto& list() { return Database::instance()->enemies->enemies(); }
  static std::string nameAndId(const int id) { return Database::instance()->enemyNameAndId(id); }
};
template <> struct GameObjectData<TroopPicker> {
  static auto& list() { return Database::instance()->troops->troops(); }
  static std::string nameAndId(const int id) { return Database::instance()->troopNameAndId(id); }
};
template <> struct GameObjectData<StatePicker> {
  static auto& list() { return Database::instance()->states->states(); }
  static std::string nameAndId(const int id) { return Database::instance()->stateNameAndId(id); }
};
template <> struct GameObjectData<AnimationPicker> {
  static auto& list() { return Database::instance()->animations->animations(); }
  static std::string nameAndId(const int id) { return Database::instance()->animationNameAndId(id); }
};
template <> struct GameObjectData<TilesetPicker> {
  static auto& list() { return Database::instance()->tilesets->tilesets(); }
  static std::string nameAndId(const int id) { return Database::instance()->tilesetNameAndId(id); }
};
template <> struct GameObjectData<CommonEventPicker> {
  static auto& list() { return Database::instance()->commonEvents->events(); }
  static std::string nameAndId(const int id) { return Database::instance()->commonEventNameAndId(id); }
};
// clang-format on

/**
 * A button showing the selected database object that opens a picker to choose another, modelled on the MV editor's
 * GameObjectBox. @p Picker is the ObjectPicker for the kind of object, ActorPicker for actors and so on.
 *
 * Like the other boxes it shows nothing while disabled, so only the choice that's in use has a value next to it.
 */
template <typename Picker>
class GameObjectBox {
public:
  void setup(const int id) { m_id = id; }
  [[nodiscard]] int id() const { return m_id; }

  /**
   * Lets 0 be chosen and shows it as @p text, like GameObjectBox's includeZero and zeroText.
   */
  void setZeroText(std::string text) { m_zeroText = std::move(text); }

  /**
   * Draws the box @p width wide and handles its picker. Returns true when another object was chosen.
   */
  bool draw(const float width = -1.f) {
    using Data = GameObjectData<Picker>;
    ImGui::PushID(this);
    const bool disabled = (ImGui::GetCurrentContext()->CurrentItemFlags & ImGuiItemFlags_Disabled) != 0;
    std::string text;
    if (!disabled) {
      text = m_id == 0 && m_zeroText ? *m_zeroText : Data::nameAndId(m_id);
    }
    if (ImGui::EllipsesButton(std::format("{}##game_object_box", text).c_str(), {width, 0})) {
      m_picker.emplace(Data::list(), m_id);
      if (m_zeroText) {
        m_picker->setUseDummyEntry(*m_zeroText);
      }
      m_picker->setOpen(true);
    }

    bool changed = false;
    if (m_picker) {
      if (const auto [closed, confirmed] = m_picker->draw(); closed) {
        if (confirmed) {
          changed = m_picker->selection() != m_id;
          m_id = m_picker->selection();
        }
        m_picker.reset();
      }
    }
    ImGui::PopID();
    return changed;
  }

private:
  int m_id{1};
  std::optional<std::string> m_zeroText;
  std::optional<Picker> m_picker;
};

/**
 * A button showing the selected switch or variable that opens a picker to choose another, modelled on the MV editor's
 * GameSwitchBox and GameVariableBox.
 */
template <VariableSwitchPicker::Type Kind>
class GameDataBox {
public:
  void setup(const int id) { m_id = id; }
  [[nodiscard]] int id() const { return m_id; }

  /**
   * Draws the box @p width wide and handles its picker. Returns true when another switch or variable was chosen.
   */
  bool draw(const float width = -1.f) {
    ImGui::PushID(this);
    const bool disabled = (ImGui::GetCurrentContext()->CurrentItemFlags & ImGuiItemFlags_Disabled) != 0;
    std::string text;
    if (!disabled) {
      text = Kind == VariableSwitchPicker::Type::Variable ? Database::instance()->variableNameAndId(m_id) : Database::instance()->switchNameAndId(m_id);
    }
    if (ImGui::EllipsesButton(std::format("{}##game_data_box", text).c_str(), {width, 0})) {
      const auto& system = Database::instance()->system;
      m_picker.emplace(Kind, Kind == VariableSwitchPicker::Type::Variable ? system->variables() : system->switches(), m_id);
      m_picker->setOpen(true);
    }

    bool changed = false;
    if (m_picker) {
      if (const auto [closed, confirmed] = m_picker->draw(); closed) {
        if (confirmed) {
          changed = m_picker->selection() != m_id;
          m_id = m_picker->selection();
        }
        m_picker.reset();
      }
    }
    ImGui::PopID();
    return changed;
  }

private:
  int m_id{1};
  std::optional<VariableSwitchPicker> m_picker;
};

using GameSwitchBox = GameDataBox<VariableSwitchPicker::Type::Switch>;
using GameVariableBox = GameDataBox<VariableSwitchPicker::Type::Variable>;
