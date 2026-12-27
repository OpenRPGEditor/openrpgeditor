#ifndef ORE_TEMPLATE_CONTROLLER_HPP
#define ORE_TEMPLATE_CONTROLLER_HPP

#include "Database/EventCode.hpp"
#include "Database/Template.hpp"
#include "Database/TemplateColor.hpp"
#include "Editor/Database/RecordSelection.hpp"
#include <algorithm>
#include <cstddef>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace editor {
class TemplateController {
public:
  using Type = Template::TemplateType;
  using Json = record::Json;

  static constexpr int CATEGORY = 16;

  explicit TemplateController(record::Selection& selected)
  : m_selected(&selected) {}

  [[nodiscard]] static Json newTemplate(std::size_t count, std::string_view name) {
    return {{"id", count + 1}, {"name", name}, {"note", ""}, {"type", std::to_underlying(Type::Command)}, {"commands", ""}, {"parameters", Json::array()}};
  }

  [[nodiscard]] const Json& records() const {
    return record::field(m_selected->pages.document(), "templates");
  }

  [[nodiscard]] std::optional<int> add(std::string_view name) {
    const auto& items = records();
    if (!currentDocument() || !items.is_array()) {
      return {};
    }

    const auto index = items.size();
    if (!m_selected->pages.set("/templates/-", newTemplate(index, name))) {
      return {};
    }

    return static_cast<int>(index);
  }

  [[nodiscard]] std::optional<int> remove(int index) {
    if (!current() || index < 0 || m_path != std::format("/templates/{}", index)) {
      return {};
    }

    auto items = records();
    items.erase(static_cast<std::size_t>(index));
    for (auto slot = static_cast<std::size_t>(index); slot < items.size(); ++slot) {
      items.at(slot).update(Json{{"id", slot + 1}});
    }

    const int next = std::min(index, static_cast<int>(items.size()) - 1);
    if (!m_selected->pages.set("/templates", std::move(items))) {
      return {};
    }

    return next;
  }

  [[nodiscard]] Type type() const {
    return m_type;
  }

  bool setType(Type type) {
    if (!current() || m_type == Type::Event || type == m_type || (type != Type::Command && !rpgm::TemplateColor::supports(type))) {
      return false;
    }

    auto item = m_selected->value();
    item.update(Json{{"type", std::to_underlying(type)}});
    if (rpgm::TemplateColor::supports(type)) {
      auto values = rpgm::TemplateColor::parameters(type, record::field(item, "parameters"));
      item.update(Json{{"parameters", std::move(values)}});
    }

    return m_selected->pages.set(m_path, std::move(item));
  }

  bool setChannel(std::size_t channel, int value) {
    using Color = rpgm::TemplateColor;
    if (!current() || !Color::supports(m_type) || channel >= Color::CHANNELS) {
      return false;
    }

    auto values = Color::parameters(m_type, record::field(m_selected->value(), "parameters"));
    values.at(channel) = std::clamp(value, Color::minimum(m_type, channel), Color::MAXIMUM);
    return m_selected->set("parameters", std::move(values));
  }

  bool setName(std::string_view name) {
    return current() && m_selected->set("name", std::string(name));
  }

  bool setNote(std::string_view note) {
    return current() && m_selected->set("note", std::string(note));
  }

  void load() {
    // Keep the document identity without registering a new field watch for each keystroke.
    const auto owner = m_selected->pages.watchField(Json::json_pointer("/templates")).document.lock();
    m_document = std::shared_ptr<const Json>(owner, &m_selected->pages.document());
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
    if (!m_list.is_array() || !current() || path != m_path + "/" + m_key) {
      return false;
    }

    const auto& item = m_selected->value();
    const auto& source = record::field(item, "commands");
    return source.is_null() ? m_source.empty() : source == m_source;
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
  [[nodiscard]] bool currentDocument() const {
    const auto document = m_document.lock();
    return document && m_selected->pages.category() == CATEGORY && document.get() == &m_selected->pages.document();
  }

  [[nodiscard]] bool current() const {
    const auto& item = m_selected->value();
    return m_path == m_selected->path && currentDocument() && item.is_object() && typeOf(item) == m_type && record::integer(item, "id") == m_id;
  }

  static Type typeOf(const Json& item) {
    return static_cast<Type>(record::integer(item, "type"));
  }

  static bool valid(const Json& list) {
    return list.is_array() && std::ranges::all_of(list, [](const Json& command) {
             return record::field(command, "code").is_number_integer() && record::field(command, "parameters").is_array();
           });
  }

  record::Selection* m_selected;
  std::weak_ptr<const Json> m_document;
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
