#ifndef ORE_DATABASE_COMMAND_CONTROLLER_HPP
#define ORE_DATABASE_COMMAND_CONTROLLER_HPP

#include "Database/CommandSequence.hpp"
#include "Database/DatabaseField.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/TemplateController.hpp"
#include <filesystem>
#include <memory>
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
    resetTarget();
    m_watch = m_pages->watchRecord(record);
    if (!m_watch.valid() || !m_path.starts_with(record + "/") || m_path.contains('~')) {
      return false;
    }

    const auto* list = rpgm::databaseField(m_pages->document(), m_path);
    return list != nullptr && prepare(*list);
  }

  [[nodiscard]] bool openTemplate(TemplateController& source) {
    resetTarget();
    m_template = &source;
    m_watch = source.watch();
    return m_watch.valid() && source.matches(m_path) && prepare(source.list());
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
    if (!m_watch.valid() || !m_list.is_array() || m_pages->file() != m_file) {
      return false;
    }

    return m_template == nullptr || (m_template->matches(m_path) && m_template->list() == m_list);
  }

  [[nodiscard]] bool apply(const Json& command, rpgm::CommandSequence::Edit edit, std::shared_ptr<const CommandHistory> history = {}) {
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
      return m_template->update(m_path, next, std::move(history));
    }

    return m_pages->set(m_path, std::move(next), {}, std::move(history));
  }

private:
  void resetTarget() {
    m_template = nullptr;
    m_watch = {};
    m_list = nullptr;
    m_target = {};
    m_step = -1;
  }

  bool prepare(const Json& list) {
    auto snapshot = list;
    auto target = rpgm::CommandSequence(snapshot).prepare(m_row, m_insert);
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
  rpgm::CommandSequence::Target m_target;
};
} // namespace editor

#endif
