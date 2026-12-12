#include "Editor/App/Undo/UndoStack.hpp"

#include <utility>

void UndoStack::push(std::unique_ptr<UndoCommand> command) {
  if (!command || m_applying) {
    return;
  }

  // Everything that could have been redone is gone, and with it the saved state if it was among it
  if (m_cleanIndex > m_index) {
    m_cleanIndex = -1;
  }
  m_commands.resize(m_index);

  // A command isn't merged into one the saved state is right after, the saved state has to stay reachable
  if (!m_commands.empty() && m_cleanIndex != m_index && command->id() != -1 && m_commands.back()->id() == command->id() && m_commands.back()->mergeWith(*command)) {
    return;
  }

  m_commands.push_back(std::move(command));
  m_index = static_cast<int>(m_commands.size());
}

std::string UndoStack::undoText() const { return canUndo() ? m_commands[m_index - 1]->text() : std::string{}; }

std::string UndoStack::redoText() const { return canRedo() ? m_commands[m_index]->text() : std::string{}; }

void UndoStack::undo() {
  if (!canUndo()) {
    return;
  }
  m_applying = true;
  m_commands[--m_index]->undo();
  m_applying = false;
  reachedIndex();
}

void UndoStack::redo() {
  if (!canRedo()) {
    return;
  }
  m_applying = true;
  m_commands[m_index++]->redo();
  m_applying = false;
  reachedIndex();
}

const UndoCommand* UndoStack::command(const int index) const {
  if (index < 0 || index >= count()) {
    return nullptr;
  }
  return m_commands[index].get();
}

void UndoStack::clear() {
  m_commands.clear();
  m_index = 0;
  m_cleanIndex = 0;
}

void UndoStack::reachedIndex() {
  if (isClean() && m_clean) {
    m_clean();
  }
}
