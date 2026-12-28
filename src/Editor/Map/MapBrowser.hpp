#pragma once

#include "Editor/Map/MapTree.hpp"
#include "glacier/widgets/bars/MenuBar.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"

namespace editor {
class MapBrowser {
public:
  enum class Action {
    Properties,
    New,
    Sample,
    SavePreset,
    Copy,
    Paste,
    Delete,
    Shift,
    Dungeon,
    Cut,
    Merge,
    Split,
  };

  explicit MapBrowser(Project& project);

  [[nodiscard]] bool ready() const {
    return m_ready;
  }

  [[nodiscard]] bool filtering() const {
    return !m_search->text().empty();
  }

  [[nodiscard]] bool focused() const;

  glacier::JsonLayout& widget() {
    return m_form;
  }

  MapTree& tree() {
    return *m_tree;
  }

  void setDocument(MapTreeDocument& document);
  void clearDocument();
  void open(int index);

  [[nodiscard]] bool menuOpen() const {
    return m_menu && m_menu->openMenuIndex() >= 0;
  }

  void renderOverlay(glacier::render::Renderer& renderer, const glacier::Theme& theme, glacier::Rect viewport);
  std::function<bool()> canPaste;
  std::function<bool()> canGenerateDungeon;
  // Map commands use persistent IDs. Zero is the project root.
  glacier::Signal<Action, int> actionRequested;
  glacier::Signal<> changed;
  glacier::Signal<std::string> failed;
  void refresh();
  void select(int index);
  void find();
  bool handle(const glacier::render::InputEvent& event);
  glacier::Signal<int> mapRequested;

private:
  void moveToMatch(int direction);
  int mapId(int row) const;
  bool enabled(Action action, int id) const;
  void request(Action action, int id);
  void showMenu(int row, glacier::Vec2 point);
  void fitMenu(float height);
  void buildMenuPage();
  void toggleState(int id, MapStateType state);
  Project& m_project;
  MapTreeDocument* m_document{};
  std::vector<std::unique_ptr<glacier::Action>> m_commands;
  std::vector<int> m_groups;
  std::vector<int> m_pages;
  int m_page{};
  float m_viewportHeight{};
  bool m_singleLink{};
  bool m_pageChanged{};
  std::unique_ptr<glacier::MenuBar> m_menu;
  glacier::Vec2 m_anchor{};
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
