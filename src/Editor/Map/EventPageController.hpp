#ifndef ORE_EVENT_PAGE_CONTROLLER_HPP
#define ORE_EVENT_PAGE_CONTROLLER_HPP

#include "Database/EventPages.hpp"
#include <algorithm>
#include <format>
#include <string>
#include <string_view>
#include <utility>

namespace editor {
class EventPageController {
public:
  using Json = rpgm::EventPages::Json;

  EventPageController(Json& draft, bool extensions)
  : m_pages(draft)
  , m_extensions(extensions) {}

  [[nodiscard]] Json* page(int index) const {
    return m_pages.page(index);
  }

  [[nodiscard]] int count() const {
    return m_pages.count();
  }

  [[nodiscard]] bool canInsert() const {
    return m_pages.canInsert();
  }

  [[nodiscard]] bool canRemove() const {
    return count() > 1;
  }

  [[nodiscard]] std::string name(int index) const {
    return m_extensions ? m_pages.name(index) : std::string{};
  }

  [[nodiscard]] std::string title(int index) const {
    const auto label = name(index);
    return label.empty() ? std::to_string(index + 1) : std::format("{}  {}", index + 1, label);
  }

  [[nodiscard]] bool rename(int index, std::string_view name) const {
    return m_extensions && m_pages.setName(index, name);
  }

  // Return the next selected slot, or -1 if no change was possible.
  [[nodiscard]] int insertAfter(int selected, Json row) {
    if (!m_extensions && row.is_object()) {
      row.erase("name");
    }

    if (count() > 0 && (selected < 0 || selected >= count())) {
      return -1;
    }

    const int index = count() == 0 ? 0 : selected + 1;
    return m_pages.insert(index, std::move(row)) ? index : -1;
  }

  [[nodiscard]] int remove(int index, int selected) {
    if (!canRemove() || selected < 0 || selected >= count() || !m_pages.remove(index)) {
      return -1;
    }

    return std::min(selected - static_cast<int>(index < selected), count() - 1);
  }

  bool move(int from, int to) {
    return m_pages.move(from, to);
  }

private:
  rpgm::EventPages m_pages;
  bool m_extensions;
};
} // namespace editor

#endif
