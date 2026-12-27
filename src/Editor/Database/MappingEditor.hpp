#pragma once
#include "Editor/Database/MappingController.hpp"
#include "Editor/Database/RecordForm.hpp"

namespace editor {
class MappingEditor final : public glacier::Widget {
public:
  explicit MappingEditor(DatabasePages& pages);
  void refresh();
  void filter(std::string_view text, bool byName);
  void setGeometry(const glacier::Rect& rect) override;
  bool handle(const glacier::render::InputEvent& event, glacier::Rect viewport);
  glacier::Signal<> fileChanged;

private:
  void changeTab(int tab);
  void rebuild(const MappingController::Entry* preferred = nullptr);
  bool applied(MappingController::Result result);
  void select(int row);
  void rename(std::string_view text);
  void resizeList();
  void editMapping(bool remove);
  void message(std::string text);
  DatabasePages& m_pages;
  record::Form m_form;
  glacier::TabWidget* m_tabs{};
  glacier::TabWidget* m_importTabs{};
  glacier::TableView* m_table{};
  std::vector<int> m_rows;
  MappingController m_controller{m_pages};
  std::vector<MappingController::Entry> m_entries;
  std::string m_filter;
  int m_tab{};
  bool m_sync{}, m_byName{};
  glacier::Vec2 m_pointer{};
};
} // namespace editor
