#pragma once
#include "Editor/Widgets/EllipsisButton.hpp"
#include "glacier/widgets/buttons/RadioButton.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/ScriptEditor.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include <array>
#include <nlohmann/json.hpp>

namespace editor {
class VariableOperandForm final : public glacier::Widget {
public:
  explicit VariableOperandForm(glacier::Widget* parent = nullptr);

  bool ready() const {
    return m_ready;
  }

  void load(const nlohmann::ordered_json& parameters, bool named, bool mz);
  void write(nlohmann::ordered_json& parameters) const;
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

  glacier::ComboBox* category() const {
    return m_category;
  }

  glacier::Signal<> chooseVariable;
  glacier::Signal<> changed;

private:
  void select(size_t operand);
  bool m_ready{}, m_loading{};
  size_t m_operand{};
  size_t m_operation{};
  std::array<glacier::RadioButton*, 6> m_operations{};
  std::array<glacier::RadioButton*, 5> m_sources{};
  glacier::SpinBox *m_constant{}, *m_id{}, *m_minimum{}, *m_maximum{}, *m_data{}, *m_property{};
  glacier::PushButton* m_pick{};
  glacier::ComboBox* m_category{};
  glacier::ScriptEditor* m_script{};
};
} // namespace editor
