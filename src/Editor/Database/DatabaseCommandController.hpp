#ifndef ORE_DATABASE_COMMAND_CONTROLLER_HPP
#define ORE_DATABASE_COMMAND_CONTROLLER_HPP

#include "Database/CommandSequence.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/TemplateController.hpp"
#include "Editor/Map/Commands/EventCommands.hpp"
#include <filesystem>
#include <string>
#include <utility>

namespace editor {
// One transaction per dialog. An imported record can have exactly the same
// command list, so compare the originating slot as well as the file.
class DatabaseCommandController {
  using Json = DatabasePages::Json;

public:
  DatabaseCommandController(DatabasePages& pages, std::string path, int row, bool insert = false)
  : m_pages(&pages)
  , m_file(pages.file())
  , m_path(std::move(path))
  , m_row(row)
  , m_insert(insert) {}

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
    return m_target.command;
  }

  [[nodiscard]] const std::string& dialogue() const {
    return m_target.dialogue;
  }

  [[nodiscard]] int selectedStep() const {
    return m_step;
  }

  [[nodiscard]] bool hasElse() const {
    return m_target.hasElse;
  }

  [[nodiscard]] bool current() const {
    if (!m_list.is_array() || m_pages->file() != m_file) {
      return false;
    }

    return m_template != nullptr ? m_template->matches(m_path) && m_template->list() == m_list : m_watch.valid();
  }

  [[nodiscard]] bool apply(const Json& command, rpgm::CommandSequence::Edit edit) {
    if (!current()) {
      return false;
    }

    // A refused edit leaves the snapshot intact for the next submission.
    edit.inserting = m_target.inserting();
    rpgm::CommandSequence sequence(m_list);
    m_step = sequence.apply(m_row, command, edit);
    if (m_step < 0) {
      return false;
    }

    auto next = std::move(m_list);
    if (m_template != nullptr) {
      return m_template->update(m_path, next);
    }

    return m_pages->set(m_path, std::move(next));
  }

private:
  bool prepare(const Json& list) {
    auto snapshot = list;
    auto target = EventCommandEditor(snapshot).prepare(m_row, m_insert);
    if (!target) {
      return false;
    }

    m_list = std::move(snapshot);
    m_target = std::move(*target);
    return true;
  }

  DatabasePages* m_pages;
  std::filesystem::path m_file;
  std::string m_path;
  int m_row;
  int m_step = -1;
  bool m_insert;
  DatabasePages::RecordWatch m_watch;
  TemplateController* m_template{};
  Json m_list;
  EventCommandEditor::Target m_target;
};
} // namespace editor

#endif
