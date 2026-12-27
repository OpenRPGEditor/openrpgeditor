#ifndef ORE_SYSTEM_CONTROLLER_HPP
#define ORE_SYSTEM_CONTROLLER_HPP

#include "Editor/Database/DatabasePages.hpp"
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace editor {
class SystemController {
  using Json = DatabasePages::Json;
  using Path = Json::json_pointer;

public:
  static constexpr int SYSTEM = 12;
  static constexpr int TYPES = 13;
  static constexpr int TERMS = 14;

  enum class Result : std::uint8_t {
    Applied,
    InvalidNumber,
    Rejected,
  };

  struct Images {
    std::string first;
    std::string second;
  };

  explicit SystemController(DatabasePages& pages)
  : m_pages(&pages) {}

  [[nodiscard]] int category() const {
    return m_pages->category();
  }

  void refresh() {
    m_category = category();
    m_watch = m_pages->watchSystem();
    m_title.reset();
  }

  [[nodiscard]] const Json& document() const {
    return m_pages->document();
  }

  [[nodiscard]] const Json* find(const Path& path) const {
    return document().contains(path) ? &document().at(path) : nullptr;
  }

  bool set(std::string_view path, Json value) {
    if (!current() || !m_pages->set(path, std::move(value))) {
      return false;
    }

    refresh();
    return true;
  }

  [[nodiscard]] bool resizeType(const std::string& key, int maximum) {
    const auto* values = find(Path{} / key);
    if (!current() || m_category != TYPES || values == nullptr || !values->is_array() || maximum < (key == "equipTypes" ? 1 : 0)) {
      return false;
    }

    auto next = *values;
    // Slot zero belongs to the engine. The displayed maximum is the last ID.
    next.get_ref<Json::array_t&>().resize(static_cast<std::size_t>(maximum) + 1, "");
    return set("/" + key, std::move(next));
  }

  [[nodiscard]] Result apply(const Path& selected, std::string_view text, const Json& audio) {
    if (!current() || m_category != SYSTEM || selected.empty()) {
      return Result::Rejected;
    }

    const auto* old = find(selected);
    if (old == nullptr) {
      return Result::Rejected;
    }

    Json value;
    if (old->is_boolean()) {
      value = !old->get<bool>();
    } else if (old->is_string()) {
      value = text;
    } else {
      value = Json::parse(text, nullptr, false);
      if (!value.is_number() || (old->is_number_integer() && !value.is_number_integer())) {
        return Result::InvalidNumber;
      }
    }

    auto target = selected;
    if (audio.is_object()) {
      target = selected.parent_pointer();
      auto cue = document().at(target);
      if (!cue.is_object() || selected.back() != "name" || !value.is_string()) {
        return Result::Rejected;
      }

      cue.at("name") = std::move(value);
      cue.update(audio);
      value = std::move(cue);
    }

    return set(target.to_string(), std::move(value)) ? Result::Applied : Result::Rejected;
  }

  [[nodiscard]] bool resizeList(bool party, bool add, Path& selected) {
    const Path path(party ? "/partyMembers" : "/magicSkills");
    const auto* values = find(path);
    if (!current() || m_category != SYSTEM || values == nullptr || !values->is_array()) {
      return false;
    }

    auto next = *values;
    if (add) {
      next.push_back(1);
    } else {
      if (selected.empty() || selected.parent_pointer() != path) {
        return false;
      }

      std::size_t index{};
      const auto& key = selected.back();
      const auto* end = key.data() + key.size();
      const auto parsed = std::from_chars(key.data(), end, index);
      if (parsed.ec != std::errc{} || parsed.ptr != end || index >= next.size()) {
        return false;
      }

      next.erase(index);
    }

    const auto count = next.size();
    if (!set(path.to_string(), std::move(next))) {
      return false;
    }

    if (add) {
      selected = path / (count - 1);
    }

    return true;
  }

  [[nodiscard]] std::optional<bool> imageGroup(const Path& field) const {
    if (category() != SYSTEM || field.empty() || !field.parent_pointer().empty()) {
      return std::nullopt;
    }

    for (const bool title : {true, false}) {
      if ((field.back() == firstKey(title) || field.back() == secondKey(title)) && hasImages(title)) {
        return title;
      }
    }

    return std::nullopt;
  }

  [[nodiscard]] bool hasImages(bool title) const {
    const auto& data = document();
    const auto valid = [&data](const char* key) {
      return data.contains(key) && data.at(key).is_string();
    };

    return valid(firstKey(title)) && valid(secondKey(title));
  }

  [[nodiscard]] std::optional<Images> requestImages(bool title) {
    m_title.reset();
    if (!current() || m_category != SYSTEM || !hasImages(title)) {
      return std::nullopt;
    }

    m_title = title;
    return Images{.first = document().at(firstKey(title)).get<std::string>(), .second = document().at(secondKey(title)).get<std::string>()};
  }

  [[nodiscard]] bool acceptImages(const std::string& first, const std::string& second) {
    const auto title = std::exchange(m_title, std::nullopt);
    if (!title || !current()) {
      return false;
    }

    auto next = document();
    next.at(firstKey(*title)) = first;
    next.at(secondKey(*title)) = second;
    return set("", std::move(next));
  }

private:
  [[nodiscard]] bool current() const {
    return category() == m_category && m_watch.valid();
  }

  static const char* firstKey(bool title) {
    return title ? "title1Name" : "battleback1Name";
  }

  static const char* secondKey(bool title) {
    return title ? "title2Name" : "battleback2Name";
  }

  DatabasePages* m_pages;
  DatabasePages::RecordWatch m_watch;
  int m_category{-1};
  std::optional<bool> m_title;
};
} // namespace editor

#endif
