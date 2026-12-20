#pragma once

#include "Editor/Map/MapTree.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"

namespace editor {
class MapBrowser {
public:
  explicit MapBrowser(Project& project);
  [[nodiscard]] bool ready() const { return m_ready; }
  [[nodiscard]] bool filtering() const { return !m_search->text().empty(); }
  [[nodiscard]] bool focused() const;
  glacier::JsonLayout& widget() { return m_form; }
  MapTree& tree() { return *m_tree; }
  void open(int index);
  void refresh();
  void select(int index);
  void find();
  bool handle(const glacier::render::InputEvent& event);
  glacier::Signal<int> mapRequested;

private:
  void moveToMatch(int direction);
  Project& m_project;
  glacier::JsonLayout m_form;
  MapTree* m_tree{};
  glacier::LineEdit* m_search{};
  glacier::PushButton* m_previous{};
  glacier::PushButton* m_next{};
  glacier::PushButton* m_clear{};
  std::vector<int> m_matches;
  int m_active{-1};
  bool m_updating{};
  bool m_ready{};
};
} // namespace editor
