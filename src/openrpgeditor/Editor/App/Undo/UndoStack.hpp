#pragma once

#include "Editor/App/Undo/UndoCommand.hpp"

#include <functional>
#include <memory>
#include <string>
#include <vector>

/**
 * The undo history of one document, like a QUndoStack.
 *
 * The stack keeps the commands that can be undone below its index and the ones that can be redone above it. Pushing a
 * command throws away everything that could be redone.
 *
 * The clean index is where the document was last saved. Undoing or redoing back to it calls the clean function, which
 * marks the document as saved again, so the editor doesn't report changes that have all been undone.
 */
class UndoStack {
public:
  UndoStack() = default;
  UndoStack(const UndoStack&) = delete;
  UndoStack& operator=(const UndoStack&) = delete;

  /**
   * Adds @p command, made after the change it describes, merging it into the previous command when they share an id
   * and the previous one accepts it. Does nothing while a command is being undone or redone, so the changes undo() and
   * redo() make aren't recorded as new steps.
   */
  void push(std::unique_ptr<UndoCommand> command);

  [[nodiscard]] bool canUndo() const { return m_index > 0; }
  [[nodiscard]] bool canRedo() const { return m_index < static_cast<int>(m_commands.size()); }
  [[nodiscard]] std::string undoText() const;
  [[nodiscard]] std::string redoText() const;
  void undo();
  void redo();

  /**
   * Whether a command is being undone or redone right now.
   */
  [[nodiscard]] bool isApplying() const { return m_applying; }

  [[nodiscard]] int index() const { return m_index; }
  [[nodiscard]] int count() const { return static_cast<int>(m_commands.size()); }
  [[nodiscard]] const UndoCommand* command(int index) const;

  /**
   * Marks the current index as where the document was saved.
   */
  void setClean() { m_cleanIndex = m_index; }
  [[nodiscard]] bool isClean() const { return m_index == m_cleanIndex; }
  /**
   * Called with no arguments when undoing or redoing reaches the clean index.
   */
  void setCleanFunction(std::function<void()> function) { m_clean = std::move(function); }

  void clear();

private:
  void reachedIndex();

  std::vector<std::unique_ptr<UndoCommand>> m_commands;
  int m_index{0};
  // -1 when the saved state can't be reached anymore, after the commands that led back to it were thrown away
  int m_cleanIndex{0};
  bool m_applying{false};
  std::function<void()> m_clean;
};
