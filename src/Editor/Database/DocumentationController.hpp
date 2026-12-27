#ifndef ORE_DOCUMENTATION_CONTROLLER_HPP
#define ORE_DOCUMENTATION_CONTROLLER_HPP

#include "Editor/Database/DatabasePages.hpp"
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <utility>

namespace editor {
class DocumentationController {
  using Json = DatabasePages::Json;

public:
  enum class Action : std::uint8_t {
    Add,
    Remove,
    Up,
    Down,
  };

  explicit DocumentationController(DatabasePages& pages)
  : m_pages(&pages) {}

  void refresh() {
    m_watch = m_pages->watchDocumentation();
  }

  [[nodiscard]] bool current() const {
    return m_pages->category() == DatabasePages::DOCUMENTATION_CATEGORY && m_watch.valid();
  }

  [[nodiscard]] int count() const {
    if (!current()) {
      return 0;
    }

    const auto& docs = m_pages->document().at("docs");
    return docs.empty() ? 0 : static_cast<int>(docs.front().at("names").size());
  }

  [[nodiscard]] const std::string& name(int index) const {
    return field("names", index);
  }

  [[nodiscard]] const std::string& text(int index) const {
    return field("texts", index);
  }

  [[nodiscard]] bool rename(int index, std::string_view name) {
    return edit("names", index, name);
  }

  [[nodiscard]] bool write(int index, std::string_view text) {
    return edit("texts", index, text);
  }

  [[nodiscard]] bool change(Action action, int& index, std::string_view title) {
    if (!current()) {
      return false;
    }

    const int size = count();
    if (action != Action::Add && (index < 0 || index >= size)) {
      return false;
    }

    auto docs = m_pages->document().at("docs");
    if (docs.empty()) {
      docs.push_back({{"names", Json::array()}, {"texts", Json::array()}});
    }

    auto& names = docs.front().at("names");
    auto& texts = docs.front().at("texts");
    int next = index;
    if (action == Action::Add) {
      names.push_back(title);
      texts.push_back("");
      next = size;
    } else if (action == Action::Remove) {
      names.erase(index);
      texts.erase(index);
      if (next == size - 1) {
        --next;
      }
    } else {
      next += action == Action::Up ? -1 : 1;
      if (next < 0 || next >= size) {
        return false;
      }

      names.at(next).swap(names.at(index));
      texts.at(next).swap(texts.at(index));
    }

    if (!m_pages->set("/docs", std::move(docs))) {
      return false;
    }

    index = next;
    refresh();
    return true;
  }

private:
  [[nodiscard]] const std::string& field(std::string_view key, int index) const {
    return m_pages->document().at("docs").front().at(key).at(index).get_ref<const std::string&>();
  }

  bool edit(std::string_view key, int index, std::string_view value) {
    if (index < 0 || index >= count() || !m_pages->set(std::format("/docs/0/{}/{}", key, index), value)) {
      return false;
    }

    refresh();
    return true;
  }

  DatabasePages* m_pages;
  DatabasePages::RecordWatch m_watch;
};
} // namespace editor

#endif
