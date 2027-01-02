#pragma once
#include "Database/Enums.hpp"
#include "Database/Globals.hpp"
#include "Editor/Map/Commands/CharacterTargetsPriv.hpp"
#include "Editor/Widgets/EllipsisButton.hpp"
#include "glacier/widgets/buttons/RadioButton.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/ScriptEditor.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include <array>
#include <magic_enum/magic_enum.hpp>
#include <utility>
#include <vector>

struct ControlVariables;

namespace editor {
class ObjectPicker;

class VariableOperandForm final : public glacier::Widget {
public:
  explicit VariableOperandForm(glacier::Widget* parent = nullptr);

  bool ready() const {
    return m_ready;
  }

  void load(const ControlVariables& command, bool named, bool mz);
  [[nodiscard]] ControlVariables command() const;
  void translate(bool mz);

  int variableId() const {
    return m_id->value();
  }

  void setVariableId(int id) {
    m_id->setValue(id);
  }

  void setVariableLabel(std::string text) {
    m_pick->setText(std::move(text));
  }

  bool handlePopupEvent(const glacier::render::InputEvent& event);
  void renderPopups(glacier::render::Renderer& renderer, const glacier::Theme& theme);
  void hidePopups();

  void setMap(const MapState* map, const nlohmann::ordered_json& draft) {
    m_characters.setMap(map, draft);
  }

  void setTroopMembers(std::vector<std::string> names) {
    m_members = std::move(names);
  }

  [[nodiscard]] bool hasTargetSelector() const {
    return m_target->isVisible();
  }

  void openDataPicker(ObjectPicker& picker, bool grouped) const;
  void acceptData(int id);

  glacier::Signal<> chooseData;
  glacier::Signal<> chooseVariable;
  glacier::Signal<> changed;

private:
  void select(VariableControlOperand operand);
  void showCategory(GameDataType type);
  void refreshTargets(int value);
  void refreshRecord();
  void refreshSources();
  [[nodiscard]] bool usesValue() const;

  struct CategoryDraft {
    int value{};
    int property{};
  };

  std::array<CategoryDraft, magic_enum::enum_count<GameDataType>()> m_categories{};
  GameDataType m_type{GameDataType::Item};
  bool m_ready{}, m_loading{}, m_mz{};
  VariableControlOperand m_operand{VariableControlOperand::Constant};
  VariableControlOperation m_operation{VariableControlOperation::Set};
  std::array<glacier::RadioButton*, magic_enum::enum_integer(VariableControlOperation::Mod) + 1> m_operations{};
  std::array<glacier::RadioButton*, magic_enum::enum_integer(VariableControlOperand::Script) + 1> m_sources{};
  glacier::SpinBox *m_constant{}, *m_id{}, *m_minimum{}, *m_maximum{}, *m_data{}, *m_property{};
  glacier::PushButton* m_dataPicker{};
  glacier::PushButton* m_pick{};
  glacier::ComboBox *m_category{}, *m_target{}, *m_source{};
  CharacterTargets m_characters;
  std::vector<std::string> m_members;
  std::vector<int> m_targets;
  std::vector<int> m_selectors;
  glacier::ScriptEditor* m_script{};
};
} // namespace editor
