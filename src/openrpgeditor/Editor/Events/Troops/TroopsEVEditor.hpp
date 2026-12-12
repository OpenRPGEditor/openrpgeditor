#pragma once

#include "Database/Troop.hpp"
#include "Editor/Events/Troops/TroopsEVPage.hpp"

#include <memory>
#include <optional>
#include <vector>

/**
 * A troop's battle event: its pages as tabs, with buttons to copy, paste, delete and clear them.
 */
class TroopsEVEditor {
public:
  void setTroop(Troop* troop);
  void draw();

  // A copy of a page, with copies of its commands rather than the commands themselves
  [[nodiscard]] static Troop::Page copyPage(const Troop::Page& page);
  // A new page, as the editor makes them: no conditions, and no commands but the list's end
  [[nodiscard]] static Troop::Page newPage();

private:
  void drawPageButtons();

  Troop* m_troop{nullptr};
  // One per page of the troop's
  std::vector<std::unique_ptr<TroopsEVPage>> m_pages;
  int m_selectedPage{0};
  // A page to select in the tabs on the next frame, as when it's been added
  std::optional<int> m_selectPage;
  // Copied pages can be pasted into any troop
  static std::optional<Troop::Page> s_copiedPage;
};
