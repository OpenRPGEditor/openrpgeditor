#pragma once
#include "Editor/Database/RecordCommands.hpp"
#include "Editor/Database/TemplateController.hpp"
#include "glacier/core/Signal.hpp"
#include <string>

namespace editor {

class TemplateEditor final : public glacier::Widget {
public:
  explicit TemplateEditor(DatabasePages& pages);
  void refresh();
  void filter(std::string_view text, bool byName);
  void setGeometry(const glacier::Rect& rect) override;
  bool handle(const glacier::render::InputEvent& event, glacier::Rect viewport);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;
  glacier::Signal<std::string, int, bool> commandRequested;
  [[nodiscard]] record::RecordCommands* commandList() const;

  [[nodiscard]] TemplateController& controller() {
    return m_controller;
  }

  bool update(std::string_view path, const record::Json& commands);

private:
  void show();
  void showPage();
  void refresh(int reveal);
  void changeType(int type);
  void closePopup();
  record::Selection m_record;
  record::Form m_form;
  std::unique_ptr<record::RecordCommands> m_commands;
  std::vector<int> m_rows;
  std::string m_filter;
  bool m_byName{}, m_sync{}, m_opening{};
  int m_index{}, m_page{};
  TemplateController m_controller{m_record};
  glacier::ComboBox* m_popup{};
  glacier::Vec2 m_pointer{};
};
} // namespace editor
