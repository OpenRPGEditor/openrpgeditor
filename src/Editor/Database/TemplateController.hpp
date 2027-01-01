#pragma once

#include "Database/Template.hpp"
#include "Database/TemplateColor.hpp"
#include "Database/TemplateCommands.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/RecordSelection.hpp"
#include "Editor/Map/EventExtensions.hpp"
#include "glacier/core/Translation.hpp"
#include <algorithm>
#include <cstddef>
#include <format>
#include <functional>
#include <limits>
#include <magic_enum/magic_enum.hpp>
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

  static constexpr int CATEGORY = DatabasePages::TEMPLATES_CATEGORY;

  explicit TemplateController(record::Selection& selected)
  : m_selected(&selected) {}

  [[nodiscard]] static Json newTemplate(std::size_t count, std::string_view name) {
    if (count >= std::numeric_limits<int>::max()) {
      return nullptr;
    }

    return Template(static_cast<int>(count + 1), name, "", Type::Command, "", {});
  }

  [[nodiscard]] static EventExtensions::TemplateTarget eventTarget(DatabasePages& pages, std::function<bool()> commit, std::function<void()> refresh) {
    EventExtensions::TemplateTarget target;
    if (pages.category() == CATEGORY && !commit()) {
      target.error = glacier::tr("Unable to apply this value.");
      return target;
    }

    auto choices = pages.eventTemplates();
    if (!choices.watch.valid()) {
      target.error = pages.error();
      return target;
    }

    target.names.swap(choices.names);
    target.names.emplace(0, glacier::trFormat("New Event Template {}", choices.count + 1));
    target.load = [&pages, choices](int slot) {
      return pages.readEventTemplate(choices, slot);
    };

    target.save = [&pages, commit = std::move(commit), refresh = std::move(refresh), choices = std::move(choices), appended = 0](int slot, std::string_view name,
                                                                                                                                 const Json& event) mutable -> std::string {
      const bool active = pages.category() == CATEGORY;
      if (active && !commit()) {
        return glacier::tr("Unable to apply this value.");
      }

      if (slot == 0) {
        slot = appended;
      }

      if (!pages.saveEventTemplate(choices, slot, name, event)) {
        return pages.error();
      }

      const bool saved = pages.saveTemplates();
      const auto error = pages.error();
      if (!saved) {
        // Our edit invalidated the picker. Retry the staged row, even for a new template.
        const auto staged = pages.eventTemplates();
        choices.watch = staged.watch;
        if (slot == 0) {
          appended = static_cast<int>(staged.count);
        }
      }

      if (active) {
        refresh();
      }

      return saved ? std::string{} : error;
    };

    return target;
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
    item.update(Json{{"type", magic_enum::enum_integer(type)}});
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
    m_commands = {};
    if (!item.is_object() || (m_type != Type::Event && m_type != Type::Command)) {
      return;
    }

    m_source = record::text(item, "commands");
    m_commands = rpgm::TemplateCommands(m_type, m_source);
  }

  [[nodiscard]] int pageCount() const {
    return m_commands.pageCount();
  }

  bool selectPage(int page) {
    m_list = m_commands.list(page);
    if (!m_list.is_array()) {
      return false;
    }

    m_page = page;
    m_key = m_type == Type::Event ? std::format("commands/pages/{}/list", page) : "commands";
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
    if (!matches(path)) {
      return false;
    }

    auto next = m_commands.replace(m_page, commands);
    if (!next) {
      return false;
    }

    if (!m_selected->set("commands", *next)) {
      m_commands = rpgm::TemplateCommands(m_type, m_source);
      return false;
    }

    m_list = commands;
    m_source = std::move(*next);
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
    return magic_enum::enum_cast<Type>(record::integer(item, "type")).value_or(Type::Command);
  }

  record::Selection* m_selected;
  std::weak_ptr<const Json> m_document;
  Type m_type{};
  int m_id{};
  std::string m_path;
  std::string m_key;
  std::string m_source;
  rpgm::TemplateCommands m_commands;
  int m_page{};
  Json m_list;
};
} // namespace editor
