#pragma once

#include <string>

/**
 * One step of undo history, like a QUndoCommand.
 *
 * Unlike a QUndoCommand, a command is pushed after the change it describes has been made, since the editor makes its
 * changes as the user edits, so UndoStack::push() doesn't call redo(). undo() and redo() have to be able to run any
 * number of times, one after the other.
 */
class UndoCommand {
public:
  explicit UndoCommand(std::string text)
  : m_text(std::move(text)) {}
  virtual ~UndoCommand() = default;

  UndoCommand(const UndoCommand&) = delete;
  UndoCommand& operator=(const UndoCommand&) = delete;

  virtual void undo() = 0;
  virtual void redo() = 0;

  /**
   * Commands with the same id that isn't -1 can be merged into the one before them, see mergeWith().
   */
  [[nodiscard]] virtual int id() const { return -1; }
  /**
   * Merges @p other, which was pushed right after this command and has the same id, into this one. Returns false to
   * keep them separate.
   */
  virtual bool mergeWith(const UndoCommand& other) { return false; }

  [[nodiscard]] const std::string& text() const { return m_text; }
  void setText(std::string text) { m_text = std::move(text); }

private:
  std::string m_text;
};
