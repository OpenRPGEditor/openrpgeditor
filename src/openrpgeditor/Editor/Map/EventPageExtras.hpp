#pragma once
#include "Editor/Picker/ObjectPicker.hpp"
#include "Editor/Widgets/HeaderedGroupBox.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include <array>
#include <filesystem>
#include <nlohmann/json.hpp>
namespace editor {
class EventPageExtras final : public glacier::Widget {
public:
  explicit EventPageExtras(glacier::Widget* parent = nullptr);
  void setDataDirectory(const std::filesystem::path& data);
  void setGroupedObjects(bool grouped) { m_grouped = grouped; }
  [[nodiscard]] bool pickerOpen() const { return m_picker.isOpen(); }
  void setHideDisabledValues(bool hide);
  void setPage(nlohmann::ordered_json* page);
  bool handle(const glacier::render::InputEvent& event);
  bool handleWheel(float delta, glacier::Vec2 pointer);
  void renderPopups(glacier::render::Renderer&, const glacier::Theme&);
  void setGeometry(const glacier::Rect&) override;

private:
  void refresh(size_t i);
  void updateName(size_t i);
  ObjectPicker m_picker;
  std::array<ObjectPicker::Objects, 4> m_objects;
  std::array<int, 6> m_selected{};
  size_t m_active{};
  bool m_grouped{};
  bool m_hide = true;
  std::array<glacier::LineEdit*, 6> m_blank{};
  glacier::Label* m_compare{};
  nlohmann::ordered_json* m_page{};
  std::array<HeaderedGroupBox*, 6> m_groups{};
  std::array<glacier::PushButton*, 6> m_ids{};
  glacier::SpinBox* m_value{};
  glacier::ComboBox* m_self{};
  glacier::ScopedConnection m_translation;
};
} // namespace editor
