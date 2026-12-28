#pragma once
#include "Editor/Picker/ObjectPicker.hpp"
#include "glacier/widgets/containers/HeaderedGroupBox.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/containers/WidgetType.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include <array>
#include <nlohmann/json.hpp>

namespace editor {
class EventPageExtras final : public glacier::Widget {
public:
  static constexpr glacier::WidgetType DESIGNER_TYPE{.name = "EventPageExtras", .category = "Events", .baseClass = "Widget", .customRendering = false};

  explicit EventPageExtras(glacier::Widget* parent = nullptr);
  using NameProvider = std::function<ObjectPicker::Commit(bool variables, ObjectPicker::Objects& names)>;
  void refreshObjects(const NameProvider& names = {});

  [[nodiscard]] bool groupedObjects() const {
    return m_grouped;
  }

  [[nodiscard]] bool hideDisabledValues() const {
    return m_hide;
  }

  void setGroupedObjects(bool grouped) {
    m_grouped = grouped;
  }

  [[nodiscard]] bool pickerOpen() const {
    return m_picker.isOpen();
  }

  void setHideDisabledValues(bool hide);
  void setPage(nlohmann::ordered_json* page);

  [[nodiscard]] const ObjectPicker::Objects& variableNames() const {
    return m_objects.at(1);
  }

  void openControlPicker(ObjectPicker& picker, int selected, bool variable);
  [[nodiscard]] std::string controlLabel(int id, bool variable) const;
  bool handle(const glacier::render::InputEvent& event);
  bool handleWheel(float delta, glacier::Vec2 pointer);
  void renderPopups(glacier::render::Renderer&, const glacier::Theme&);
  void setGeometry(const glacier::Rect&) override;

private:
  void openPicker(ObjectPicker& picker, size_t index, int selected, std::string title);
  void refresh(size_t i);
  void updateName(size_t i);
  ObjectPicker m_picker;
  std::array<ObjectPicker::Commit, 2> m_edits;
  std::array<ObjectPicker::Objects, 4> m_objects;
  std::array<int, 6> m_selected{};
  size_t m_active{};
  bool m_grouped{};
  bool m_hide = true;
  std::array<glacier::LineEdit*, 6> m_blank{};
  glacier::Widget* m_threshold{};
  glacier::LineEdit* m_thresholdBlank{};
  glacier::JsonLayout* m_form{};
  bool m_ready{};
  nlohmann::ordered_json* m_page{};
  std::array<glacier::HeaderedGroupBox*, 6> m_groups{};
  std::array<glacier::PushButton*, 6> m_ids{};
  glacier::SpinBox* m_value{};
  glacier::ComboBox* m_self{};
};
} // namespace editor
