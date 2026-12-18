#pragma once

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

/**
 * The undo history of something edited as a whole, as a dialog's copy of what it edits: a snapshot after each change.
 *
 * Each snapshot has a key that tells snapshots apart, such as the state serialized. record() is called with the current
 * state, once a frame for instance, and keeps a new snapshot only when its key differs from the current one's, so it
 * needn't know what changed or where. Recording a change throws away what could be redone.
 */
template <typename State>
class SnapshotHistory {
public:
  // Starts the history over at @p state
  void reset(std::string key, State state) {
    m_snapshots.clear();
    m_snapshots.push_back({std::move(key), std::move(state)});
    m_index = 0;
  }

  // Keeps @p state if its key differs from the current snapshot's. Returns whether it did.
  bool record(std::string key, State state) {
    if (!m_snapshots.empty() && m_snapshots[m_index].key == key) {
      return false;
    }
    m_snapshots.resize(m_index + 1);
    m_snapshots.push_back({std::move(key), std::move(state)});
    // The oldest are let go, beyond the limit
    if (static_cast<int>(m_snapshots.size()) > m_limit) {
      m_snapshots.erase(m_snapshots.begin(), m_snapshots.begin() + (static_cast<int>(m_snapshots.size()) - m_limit));
    }
    m_index = static_cast<int>(m_snapshots.size()) - 1;
    return true;
  }

  // Whether @p key differs from the current snapshot's, so a state that's costly to copy needn't be until it's kept
  [[nodiscard]] bool differs(const std::string& key) const { return m_snapshots.empty() || m_snapshots[m_index].key != key; }
  [[nodiscard]] bool canUndo() const { return m_index > 0; }
  [[nodiscard]] bool canRedo() const { return m_index + 1 < static_cast<int>(m_snapshots.size()); }

  // The state to go back to, or nullptr if there's none
  const State* undo() {
    if (!canUndo()) {
      return nullptr;
    }
    return &m_snapshots[--m_index].state;
  }
  const State* redo() {
    if (!canRedo()) {
      return nullptr;
    }
    return &m_snapshots[++m_index].state;
  }

  [[nodiscard]] int index() const { return m_index; }
  [[nodiscard]] int count() const { return static_cast<int>(m_snapshots.size()); }
  // The current snapshot, for keeping what its key leaves out, like a selection, up to date; nullptr if there's none
  State* current() { return m_snapshots.empty() ? nullptr : &m_snapshots[m_index].state; }
  void setLimit(const int limit) { m_limit = std::max(limit, 1); }

private:
  struct Snapshot {
    std::string key;
    State state;
  };
  std::vector<Snapshot> m_snapshots;
  int m_index{0};
  int m_limit{256};
};
