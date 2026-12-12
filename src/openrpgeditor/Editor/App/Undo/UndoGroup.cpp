#include "Editor/App/Undo/UndoGroup.hpp"

#include <ranges>

UndoStack& UndoGroup::stack(const std::string& document) {
  auto& stack = m_stacks[document];
  if (!stack) {
    stack = std::make_unique<UndoStack>();
  }
  return *stack;
}

UndoStack* UndoGroup::findStack(const std::string& document) {
  const auto it = m_stacks.find(document);
  return it != m_stacks.end() ? it->second.get() : nullptr;
}

void UndoGroup::removeStack(const std::string& document) { m_stacks.erase(document); }

UndoStack* UndoGroup::activeStack() { return m_active.empty() ? nullptr : findStack(m_active); }

bool UndoGroup::canUndo() {
  const auto* stack = activeStack();
  return stack && stack->canUndo();
}

bool UndoGroup::canRedo() {
  const auto* stack = activeStack();
  return stack && stack->canRedo();
}

std::string UndoGroup::undoText() {
  const auto* stack = activeStack();
  return stack ? stack->undoText() : std::string{};
}

std::string UndoGroup::redoText() {
  const auto* stack = activeStack();
  return stack ? stack->redoText() : std::string{};
}

void UndoGroup::undo() {
  if (auto* stack = activeStack()) {
    stack->undo();
  }
}

void UndoGroup::redo() {
  if (auto* stack = activeStack()) {
    stack->redo();
  }
}

void UndoGroup::setCleanAll() {
  for (const auto& stack : m_stacks | std::views::values) {
    stack->setClean();
  }
}

void UndoGroup::clear() {
  m_stacks.clear();
  m_active.clear();
}
