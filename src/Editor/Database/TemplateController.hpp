#ifndef ORE_TEMPLATE_CONTROLLER_HPP
#define ORE_TEMPLATE_CONTROLLER_HPP

#include "Database/EventCode.hpp"
#include "Database/Template.hpp"
#include "Editor/Database/RecordSelection.hpp"
#include <algorithm>
#include <cstddef>
#include <format>
#include <string>
#include <string_view>
#include <utility>

namespace editor {
class TemplateController {
public:
  using Type = Template::TemplateType;
  using Json = record::Json;

  explicit TemplateController(record::Selection& selected)
  : m_selected(&selected) {}

  [[nodiscard]] static Json newTemplate(std::size_t count, std::string_view name) {
    return {{"id", count + 1}, {"name", name}, {"note", ""}, {"type", 0}, {"commands", ""}, {"parameters", Json::array()}};
  }

  void load() {
    const auto& item = m_selected->value();
    m_type = typeOf(item);
    m_id = record::integer(item, "id");
    m_path = m_selected->path;
    m_list = nullptr;
    m_source.clear();
    m_payload = nullptr;
    if (!item.is_object() || (m_type != Type::Event && m_type != Type::Command)) {
      return;
    }

    m_source = record::text(item, "commands");
    m_payload = m_source.empty() ? Json::array() : Json::parse(m_source, nullptr, false);
  }

  [[nodiscard]] int pageCount() const {
    const auto& pages = record::field(m_payload, "pages");
    return m_type == Type::Event && pages.is_array() ? static_cast<int>(pages.size()) : 0;
  }

  bool selectPage(int page) {
    m_list = nullptr;
    m_key = "commands";
    const auto* list = &m_payload;
    if (m_type == Type::Event) {
      if (page < 0 || page >= pageCount()) {
        return false;
      }

      const auto& entry = m_payload.at("pages").at(static_cast<std::size_t>(page));
      if (!entry.contains("list")) {
        return false;
      }

      list = &entry.at("list");
      m_page = static_cast<std::size_t>(page);
      m_key = std::format("commands/pages/{}/list", page);
    }

    if (!valid(*list)) {
      return false;
    }

    // Keep an empty page editable without inserting placeholders into other pages.
    m_list = *list;
    if (m_list.empty()) {
      m_list.push_back({{"code", std::to_underlying(EventCode::Event_Dummy)}, {"indent", 0}, {"parameters", Json::array()}});
    }

    return true;
  }

  [[nodiscard]] const std::string& key() const {
    return m_key;
  }

  [[nodiscard]] const Json& list() const {
    return m_list;
  }

  [[nodiscard]] bool matches(std::string_view path) const {
    if (!m_list.is_array() || m_selected->path != m_path || path != m_path + "/" + m_key) {
      return false;
    }

    const auto& item = m_selected->value();
    const auto& source = record::field(item, "commands");
    return item.is_object() && typeOf(item) == m_type && record::integer(item, "id") == m_id && (source.is_null() ? m_source.empty() : source == m_source);
  }

  bool update(std::string_view path, const Json& commands) {
    if (!matches(path) || !valid(commands)) {
      return false;
    }

    auto& target = m_type == Type::Event ? m_payload.at("pages").at(m_page).at("list") : m_payload;
    auto previous = std::exchange(target, commands);
    auto next = m_payload.dump();
    if (!m_selected->set("commands", next)) {
      target = std::move(previous);
      return false;
    }

    m_list = commands;
    m_source = std::move(next);
    return true;
  }

private:
  static Type typeOf(const Json& item) {
    return static_cast<Type>(record::integer(item, "type"));
  }

  static bool valid(const Json& list) {
    return list.is_array() && std::ranges::all_of(list, [](const Json& command) {
             return record::field(command, "code").is_number_integer() && record::field(command, "parameters").is_array();
           });
  }

  record::Selection* m_selected;
  Type m_type{};
  int m_id{};
  std::string m_path;
  std::string m_key;
  std::string m_source;
  Json m_payload;
  std::size_t m_page{};
  Json m_list;
};
} // namespace editor

#endif
