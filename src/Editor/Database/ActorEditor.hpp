#pragma once

#include "Database/ActorDocument.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/widgets/containers/HeaderedGroupBox.hpp"

namespace editor {
class ActorEditor final : public glacier::Widget {
public:
  ActorEditor();
  bool load(const std::filesystem::path& file, bool reload = false);
  void filter(std::string_view query, bool nameOnly);
  void undo(bool redo);
  bool save();
  void discard();
  [[nodiscard]] ProjectFiles::ActorDocument& document() { return m_document; }
  [[nodiscard]] std::string_view name() const;
  void setGeometry(const glacier::Rect& area) override;
  bool handle(glacier::render::Renderer& renderer, const glacier::render::InputEvent& event, glacier::Vec2 cursor);
  bool handlePopup(const glacier::render::InputEvent& event) { return m_ready && m_class->isPopupVisible() && m_class->handlePopupEvent(event); }
  void hidePopup();
  void pollPopups();
  void renderPopups(glacier::render::Renderer& renderer, const glacier::Theme& theme);

private:
  void populate(int row);
  void updateRecord();
  void refresh(int row);
  std::string rowName(int row, bool showStatus = true) const;
  ProjectFiles::ActorDocument m_document;
  glacier::TableView* m_list{};
  glacier::HeaderedGroupBox* m_general{};
  glacier::JsonLayout* m_form{};
  glacier::LineEdit* m_name{};
  glacier::LineEdit* m_nickname{};
  glacier::ScriptEditor* m_profile{};
  glacier::ScriptEditor* m_note{};
  glacier::SpinBox* m_initial{};
  glacier::SpinBox* m_maximum{};
  glacier::ComboBox* m_class{};
  std::vector<int> m_classes;
  std::vector<int> m_visible;
  std::string m_query;
  bool m_nameOnly{};
  bool m_updating{};
  bool m_ready{};
  int m_row{-1};
  glacier::ScopedConnection m_translation;
};
} // namespace editor
