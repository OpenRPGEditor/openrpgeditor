#pragma once

#include "Database/DatabaseField.hpp"
#include "Database/EventCode.hpp"
#include "Database/JsonInteger.hpp"
#include "Database/Template.hpp"
#include <algorithm>
#include <cstddef>
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <string_view>

namespace rpgm {
// A command template stores a list. An event template stores the whole
// event in the same string, including fields owned by plugins.
class TemplateCommands {
public:
  using Json = nlohmann::ordered_json;
  using Type = Template::TemplateType;

  TemplateCommands() = default;

  TemplateCommands(Type type, std::string_view source)
  : m_type(type) {
    if (type == Type::Command || type == Type::Event) {
      m_data = source.empty() ? Json::array() : Json::parse(source, nullptr, false);
    }
  }

  [[nodiscard]] static bool validEvent(const Json& event) {
    if ((event.contains("id") && !fitsInt(event.at("id"))) || (event.contains("name") && !event.at("name").is_string()) || (event.contains("note") && !event.at("note").is_string())) {
      return false;
    }

    const auto pages = event.find("pages");
    return pages != event.end() && pages->is_array() && !pages->empty() && std::ranges::all_of(*pages, [](const Json& page) {
             const auto rows = page.find("list");
             return rows != page.end() && valid(*rows) && (!page.contains("image") || page.at("image").is_object());
           });
  }

  [[nodiscard]] static std::optional<std::string> encodeEvent(const Json& event) {
    if (!validEvent(event)) {
      return {};
    }

    return encode(event);
  }

  [[nodiscard]] const Json* event() const {
    return m_type == Type::Event && validEvent(m_data) ? &m_data : nullptr;
  }

  [[nodiscard]] int pageCount() const {
    const auto pages = m_data.find("pages");
    return m_type == Type::Event && pages != m_data.end() && pages->is_array() ? static_cast<int>(pages->size()) : 0;
  }

  [[nodiscard]] Json list(int page) const {
    const auto* rows = commands(page);
    if (rows == nullptr || !valid(*rows)) {
      return nullptr;
    }

    if (!rows->empty()) {
      return *rows;
    }

    // An insertion point belongs to the editable copy until an edit is committed.
    return Json::array({{{"code", magic_enum::enum_integer(EventCode::Event_Dummy)}, {"indent", 0}, {"parameters", Json::array()}}});
  }

  [[nodiscard]] std::optional<std::string> replace(int page, const Json& rows) {
    const auto* previous = commands(page);
    if (previous == nullptr || !valid(*previous) || !valid(rows)) {
      return {};
    }

    auto payload = encode(rows);
    if (!payload) {
      return {};
    }

    if (m_type == Type::Command) {
      m_data = rows;
      return payload;
    }

    m_data.at("pages").at(static_cast<std::size_t>(page)).at("list") = rows;
    return m_data.dump();
  }

private:
  [[nodiscard]] static std::optional<std::string> encode(const Json& value) {
    if (!storableField(value)) {
      return {};
    }

    auto payload = value.dump(-1, ' ', false, Json::error_handler_t::replace);
    if (Json::parse(payload, nullptr, false) != value) {
      return {};
    }

    return payload;
  }

  [[nodiscard]] const Json* commands(int page) const {
    if (m_type == Type::Command) {
      return &m_data;
    }

    if (page < 0 || page >= pageCount()) {
      return nullptr;
    }

    const auto& entry = m_data.at("pages").at(static_cast<std::size_t>(page));
    const auto rows = entry.find("list");
    return rows == entry.end() ? nullptr : &*rows;
  }

  static bool valid(const Json& list) {
    return list.is_array() && std::ranges::all_of(list, [](const Json& row) {
             const auto code = row.find("code");
             const auto parameters = row.find("parameters");
             return code != row.end() && fitsInt(*code) && parameters != row.end() && parameters->is_array();
           });
  }

  Type m_type{};
  Json m_data;
};
} // namespace rpgm
