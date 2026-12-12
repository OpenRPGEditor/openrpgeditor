#pragma once
#include "Database/EventCommands/Comment.hpp"
#include "Editor/Events/Commands/EventCommandDialog.hpp"

struct Dialog_Comment : EventCommandDialog<CommentCommand> {
  explicit Dialog_Comment(const std::string& name, const std::shared_ptr<CommentCommand>& command = nullptr)
  : EventCommandDialog(name, command, "Comment", 40, 8) {
    m_comment = m_command->text;
    for (const auto& next : m_command->nextComments) {
      if (next) {
        m_comment += (m_comment.empty() ? "" : "\n") + next->text;
      }
    }
  }

protected:
  void drawContents() override;
  void save() override;

private:
  // A comment's first line and the five after it
  static constexpr int MaxLines = 6;
  std::string m_comment;
};
