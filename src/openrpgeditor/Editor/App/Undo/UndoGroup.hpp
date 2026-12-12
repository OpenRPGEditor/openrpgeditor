#pragma once

#include "Editor/App/Undo/UndoStack.hpp"

#include <map>
#include <memory>
#include <string>

/**
 * The undo stacks of every open document, like a QUndoGroup. One of them is active, and Undo and Redo act on it.
 *
 * Stacks are made the first time they're asked for, so a document that's never edited doesn't have one.
 */
class UndoGroup {
public:
  UndoGroup() = default;
  UndoGroup(const UndoGroup&) = delete;
  UndoGroup& operator=(const UndoGroup&) = delete;

  /**
   * The stack for @p document, made if it doesn't exist yet.
   */
  UndoStack& stack(const std::string& document);
  [[nodiscard]] UndoStack* findStack(const std::string& document);
  void removeStack(const std::string& document);

  /**
   * Makes @p document's stack the active one, or no stack when it's empty.
   */
  void setActiveStack(const std::string& document) { m_active = document; }
  [[nodiscard]] UndoStack* activeStack();
  [[nodiscard]] const std::string& activeDocument() const { return m_active; }

  [[nodiscard]] bool canUndo();
  [[nodiscard]] bool canRedo();
  [[nodiscard]] std::string undoText();
  [[nodiscard]] std::string redoText();
  void undo();
  void redo();

  /**
   * Marks every stack's current index as saved, for when the whole project has been saved.
   */
  void setCleanAll();
  void clear();

private:
  std::map<std::string, std::unique_ptr<UndoStack>> m_stacks;
  std::string m_active;
};
