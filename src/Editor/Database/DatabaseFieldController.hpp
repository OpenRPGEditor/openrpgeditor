#ifndef ORE_DATABASE_FIELD_CONTROLLER_HPP
#define ORE_DATABASE_FIELD_CONTROLLER_HPP

#include "Database/TemplateRecords.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/DocumentationController.hpp"
#include "Editor/Database/SystemController.hpp"
#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace editor {
class DatabaseFieldController {
  using Json = DatabasePages::Json;
  using Path = Json::json_pointer;

public:
  enum class Result : std::uint8_t {
    Applied,
    Stale,
    InvalidNumber,
    DuplicateKey,
    Rejected,
  };

  enum class Action : std::uint8_t {
    Duplicate,
    Remove,
    AddConstant,
  };

  struct Field {
    std::string value;
    std::string type;
    bool editable{};
    bool toggle{};
    bool member{};
    bool constants{};
    std::optional<bool> titleImages;
  };

  explicit DatabaseFieldController(DatabasePages& pages)
  : m_pages(&pages)
  , m_system(pages) {}

  [[nodiscard]] const Field& select(const Path* path) {
    m_category = m_pages->category();
    m_file = m_pages->file();
    m_path = path != nullptr ? *path : Path{};
    m_watch = m_pages->watchField(m_path);
    m_system.refresh();
    m_field = {};
    if (path == nullptr || !m_watch.valid()) {
      return m_field;
    }

    const auto& doc = m_pages->document();
    const auto& value = doc.at(m_path);
    m_field.type = value.type_name();
    m_field.toggle = value.is_boolean();
    m_field.editable = value.is_number() || value.is_string();
    if (m_field.editable) {
      m_field.value = value.is_string() ? value.get<std::string>() : value.dump();
    }

    m_field.titleImages = m_system.imageGroup(m_path);
    const auto parent = m_path.parent_pointer();
    m_field.constants = m_category == DatabasePages::CONSTANTS_CATEGORY && !m_path.empty() && parent.empty() && value.is_array();
    if (!parent.empty() && doc.at(parent).is_array()) {
      const auto& key = parent.back();
      m_field.member = key == "traits" || key == "effects" || key == "learnings" || key == "members" || key == "actions";
    }

    return m_field;
  }

  [[nodiscard]] const Field& field() const {
    return m_field;
  }

  [[nodiscard]] bool hasDraft(std::string_view text) const {
    return m_field.editable && text != m_field.value;
  }

  [[nodiscard]] const Path& selected() const {
    return m_path;
  }

  [[nodiscard]] Result apply(std::string_view text) {
    if (!current() || m_path.empty()) {
      return Result::Stale;
    }

    const auto& previous = m_pages->document().at(m_path);
    if (previous.is_boolean()) {
      return write(m_path, !previous.get<bool>());
    }

    if (previous.is_string()) {
      return write(m_path, text);
    }

    if (!previous.is_number()) {
      return Result::Rejected;
    }

    auto number = Json::parse(text, nullptr, false);
    if (!number.is_number() || (previous.is_number_integer() && !number.is_number_integer())) {
      return Result::InvalidNumber;
    }

    return write(m_path, std::move(number));
  }

  [[nodiscard]] Result change(Action action, std::string_view label = {}) {
    if (!current()) {
      return Result::Stale;
    }

    if (action == Action::AddConstant) {
      if (!m_field.constants) {
        return Result::Rejected;
      }

      const auto slot = m_pages->document().at(m_path).size();
      return writeAndSelect(m_path / "-", Json::array({0, label}), m_path / slot / 1);
    }

    if (!m_field.member) {
      return Result::Rejected;
    }

    const auto parent = m_path.parent_pointer();
    const auto& key = m_path.back();
    const auto* end = key.data() + key.size();
    std::size_t slot{};
    const auto parsed = std::from_chars(key.data(), end, slot);
    auto list = m_pages->document().at(parent);
    if (parsed.ec != std::errc{} || parsed.ptr != end || slot >= list.size()) {
      return Result::Rejected;
    }

    if (action == Action::Duplicate) {
      const auto copy = list.at(slot);
      list.insert(list.begin() + static_cast<Json::difference_type>(slot + 1), copy);
      return writeAndSelect(parent, std::move(list), parent / (slot + 1));
    }

    list.erase(slot);
    const auto next = list.empty() ? parent : parent / std::min(slot, list.size() - 1);
    return writeAndSelect(parent, std::move(list), next);
  }

  [[nodiscard]] Result create(std::string_view text) {
    if (!current()) {
      return Result::Stale;
    }

    const auto& doc = m_pages->document();
    switch (m_category) {
    case DatabasePages::LOCALES_CATEGORY: {
      if (text.empty() || doc.contains(text)) {
        return Result::DuplicateKey;
      }

      const auto key = Path{} / std::string(text);
      if (write(key, "") != Result::Applied) {
        return Result::Rejected;
      }

      return selectCreated(key);
    }
    case DatabasePages::DOCUMENTATION_CATEGORY: {
      DocumentationController topics(*m_pages);
      topics.refresh();
      int index = -1;
      if (!topics.change(DocumentationController::Action::Add, index, text)) {
        return Result::Rejected;
      }

      return selectCreated(Path("/docs/0/names") / std::to_string(index));
    }
    case DatabasePages::TEMPLATES_CATEGORY: {
      const auto& records = doc.at("templates");
      const auto slot = records.size();
      auto item = rpgm::TemplateRecords::create(records, text);
      if (item.is_null() || write(Path("/templates/-"), std::move(item)) != Result::Applied) {
        return Result::Rejected;
      }

      return selectCreated(Path("/templates") / slot / "name");
    }
    default:
      return Result::Rejected;
    }
  }

  [[nodiscard]] std::optional<SystemController::Images> requestImages() {
    if (!current() || !m_field.titleImages) {
      return std::nullopt;
    }

    return m_system.requestImages(*m_field.titleImages);
  }

  [[nodiscard]] bool acceptImages(const std::string& first, const std::string& second) {
    return current() && m_system.acceptImages(first, second);
  }

private:
  [[nodiscard]] bool current() const {
    return m_watch.valid() && m_category == m_pages->category() && m_file == m_pages->file();
  }

  Result selectCreated(const Path& path) {
    static_cast<void>(select(&path));
    return Result::Applied;
  }

  Result writeAndSelect(const Path& path, Json value, Path selected) {
    const auto result = write(path, std::move(value));
    if (result == Result::Applied) {
      m_path = std::move(selected);
    }

    return result;
  }

  Result write(const Path& path, Json value) {
    return m_pages->set(path.to_string(), std::move(value)) ? Result::Applied : Result::Rejected;
  }

  DatabasePages* m_pages;
  SystemController m_system;
  DatabasePages::RecordWatch m_watch;
  std::filesystem::path m_file;
  int m_category{-1};
  Path m_path;
  Field m_field;
};
} // namespace editor

#endif
