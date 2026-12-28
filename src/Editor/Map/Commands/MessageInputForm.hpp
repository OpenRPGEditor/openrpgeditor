#pragma once
#include "Database/EventCode.hpp"
#include "Database/EventCommands/SelectItem.hpp"
#include "Editor/Picker/ObjectPicker.hpp"
#include "glacier/Glacier.hpp"
#include <array>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

namespace editor {
class EventPageExtras;

class MessageInputForm final : public glacier::Widget {
public:
  explicit MessageInputForm(glacier::Widget* parent = nullptr);

  bool ready() const {
    return m_ready;
  }

  bool load(int id, const nlohmann::ordered_json& args, EventPageExtras* source);

  const nlohmann::ordered_json& parameters() const {
    return m_parameters;
  }

  std::string_view error() const;
  void focusCurrent();
  void translate();
  bool handle(const glacier::render::InputEvent& event);
  void renderPopups(glacier::render::Renderer&, const glacier::Theme&);
  void hidePopups();
  glacier::Signal<> changed;

private:
  void updateName();
  void store();
  bool m_ready{}, m_loading{};
  EventCode m_code{EventCode::Event_Dummy};
  EventPageExtras* m_source{};
  SelectItemCommand m_selection;
  ObjectPicker m_picker;
  nlohmann::ordered_json m_parameters;
  glacier::JsonLayout* m_form{};
  glacier::Widget *m_group{}, *m_options{}, *m_result{}, *m_digitsGroup{}, *m_itemGroup{};
  std::array<glacier::LineEdit*, 6> m_choices{};
  glacier::ComboBox *m_background{}, *m_position{}, *m_default{}, *m_cancel{}, *m_itemType{};
  glacier::SpinBox *m_id{}, *m_digits{};
  glacier::PushButton* m_pick{};
  std::array<glacier::ComboBox*, 5> m_menus{};
};
} // namespace editor
