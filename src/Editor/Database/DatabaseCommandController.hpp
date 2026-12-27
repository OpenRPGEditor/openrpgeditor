#ifndef ORE_DATABASE_COMMAND_CONTROLLER_HPP
#define ORE_DATABASE_COMMAND_CONTROLLER_HPP

#include "Database/CommandSequence.hpp"
#include "Database/EventCode.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/TemplateController.hpp"
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace editor {
// One transaction per dialog. An imported record can have exactly the same
// command list, so compare the originating slot as well as the file.
class DatabaseCommandController {
  using Json = DatabasePages::Json;

public:
  DatabaseCommandController(DatabasePages& pages, std::string path, int row)
  : m_pages(&pages)
  , m_file(pages.file())
  , m_path(std::move(path))
  , m_row(row) {}

  [[nodiscard]] bool openRecord(const std::string& record) {
    m_watch = m_pages->watchRecord(record);
    if (!m_watch.valid() || !m_path.starts_with(record + "/") || m_path.contains('~')) {
      return false;
    }

    const Json::json_pointer key(m_path);
    const auto& data = m_pages->document();
    return data.contains(key) && prepare(data.at(key));
  }

  [[nodiscard]] bool openTemplate(TemplateController& source) {
    m_template = &source;
    return source.matches(m_path) && prepare(source.list());
  }

  [[nodiscard]] const Json& command() const {
    return m_command;
  }

  [[nodiscard]] const std::string& dialogue() const {
    return m_dialogue;
  }

  [[nodiscard]] bool hasElse() const {
    return m_hasElse;
  }

  [[nodiscard]] bool apply(const Json& command, std::optional<std::string_view> message, bool batch, bool withElse) {
    if (!m_list.is_array() || m_pages->file() != m_file) {
      return false;
    }

    if (m_template != nullptr) {
      if (!m_template->matches(m_path) || m_template->list() != m_list) {
        return false;
      }
    } else if (!m_watch.valid()) {
      return false;
    }

    auto next = std::move(m_list);
    rpgm::CommandSequence sequence(next);
    int index{};
    if (message) {
      index = sequence.setMessage(m_row, command, *message, m_insert, batch);
    } else {
      index = m_insert ? sequence.insert(m_row, command) : sequence.replace(m_row, command);
    }

    if (index < 0) {
      return false;
    }

    const auto& header = next.at(index);
    if (command.is_object() && header.contains("code") && header.at("code") == std::to_underlying(EventCode::Conditional_Branch) && !sequence.setElseBranch(index, withElse)) {
      return false;
    }

    if (m_template != nullptr) {
      return m_template->update(m_path, next);
    }

    return m_pages->set(m_path, std::move(next));
  }

private:
  bool prepare(const Json& list) {
    if (!list.is_array() || m_row < 0 || static_cast<std::size_t>(m_row) >= list.size()) {
      return false;
    }

    const auto& header = list.at(m_row);
    if (!header.contains("code") || !header.at("code").is_number_integer()) {
      return false;
    }

    m_list = list;
    const rpgm::CommandSequence sequence(m_list);
    m_insert = sequence.insertionPoint(m_row);
    if (!m_insert && sequence.generated(m_row)) {
      return false;
    }

    const auto& code = header.at("code");
    if (code == std::to_underlying(EventCode::Show_Text) || code == std::to_underlying(EventCode::Show_Scrolling_Text)) {
      auto text = sequence.messageText(m_row);
      if (!text) {
        return false;
      }

      m_dialogue = std::move(*text);
    }

    m_command = m_insert ? Json::object() : sequence.merged(m_row);
    m_hasElse = !m_insert && sequence.elseRow(m_row) >= 0;
    return true;
  }

  DatabasePages* m_pages;
  std::filesystem::path m_file;
  std::string m_path;
  int m_row;
  DatabasePages::RecordWatch m_watch;
  TemplateController* m_template{};
  Json m_list;
  Json m_command;
  std::string m_dialogue;
  bool m_insert{};
  bool m_hasElse{};
};
} // namespace editor

#endif
