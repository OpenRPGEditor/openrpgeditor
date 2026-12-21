#pragma once

#include "Database/RecordChanges.hpp"
#include "Database/State.hpp"

#include <vector>

class States final : public IModifiable {
public:
  States() {
    m_states.emplace_back();
  }

  [[nodiscard]] State* state(int id) {
    for (auto& state : m_states) {
      if (state.id() == id && state.isValid()) {
        return &state;
      }
    }

    return nullptr;
  }

  [[nodiscard]] const State* state(int id) const {
    for (auto& state : m_states) {
      if (state.id() == id && state.isValid()) {
        return &state;
      }
    }

    return nullptr;
  }

  [[nodiscard]] int count() const {
    return m_states.empty() ? 0 : static_cast<int>(m_states.size() - 1);
  }

  [[nodiscard]] std::vector<State>& states() {
    return m_states;
  }

  [[nodiscard]] const std::vector<State>& states() const {
    return m_states;
  }

  void resize(int newSize) {
    if (m_changes.resize(m_states, newSize, !signalsDisabled(), [](auto& row, int id) {
          row.setId(id);
        })) {
      setModified();
    }
  }

protected:
  void acceptValues() override {
    m_changes.accept();
  }

  void restoreValues() override {
    m_changes.restore(m_states);
  }

  void forEachChild(const std::function<void(IModifiable&)>& visit) override;

private:
  rpgm::RecordChanges<State> m_changes;
  std::vector<State> m_states;
};
