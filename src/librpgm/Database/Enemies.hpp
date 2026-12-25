#pragma once

#include "Database/Enemy.hpp"
#include "Database/RecordChanges.hpp"

class Enemies final : public IModifiable {
public:
  Enemies() {
    m_enemies.emplace_back();
  }

  [[nodiscard]] Enemy* enemy(const int id) {
    for (auto& enemy : m_enemies) {
      if (enemy.id() == id && enemy.isValid()) {
        return &enemy;
      }
    }

    return nullptr;
  }

  [[nodiscard]] const Enemy* enemy(const int id) const {
    for (const auto& enemy : m_enemies) {
      if (enemy.id() == id && enemy.isValid()) {
        return &enemy;
      }
    }

    return nullptr;
  }

  [[nodiscard]] std::vector<Enemy>& enemies() {
    return m_enemies;
  }

  [[nodiscard]] const std::vector<Enemy>& enemies() const {
    return m_enemies;
  }

  int count() const {
    return m_enemies.empty() ? 0 : static_cast<int>(m_enemies.size() - 1);
  }

  void resize(int newSize) {
    if (m_changes.resize(m_enemies, newSize, !signalsDisabled(), [](auto& row, int id) {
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
    m_changes.restore(m_enemies);
  }

  void forEachChild(const std::function<void(IModifiable&)>& visit) override;

private:
  rpgm::RecordChanges<Enemy> m_changes;
  std::vector<Enemy> m_enemies;
};