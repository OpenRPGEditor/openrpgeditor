#pragma once

#include "Database/Item.hpp"
#include "Database/RecordChanges.hpp"

class Items final : public IModifiable {
public:
  Items() {
    m_items.emplace_back();
  }

  static Items load(std::string_view filename);
  void serialize(std::string_view filename);

  [[nodiscard]] Item* item(const int id) {
    for (auto& item : m_items) {
      if (item.id() == id && item.isValid()) {
        return &item;
      }
    }

    return nullptr;
  }

  [[nodiscard]] const Item* item(const int id) const {
    for (const auto& item : m_items) {
      if (item.id() == id && item.isValid()) {
        return &item;
      }
    }

    return nullptr;
  }

  std::vector<Item>& items() {
    return m_items;
  }

  const std::vector<Item>& items() const {
    return m_items;
  }

  int count() const {
    return m_items.empty() ? 0 : static_cast<int>(m_items.size() - 1);
  }

  void resize(int newSize) {
    if (m_changes.resize(m_items, newSize, !signalsDisabled(), [](auto& row, int id) {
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
    m_changes.restore(m_items);
  }

  void forEachChild(const std::function<void(IModifiable&)>& visit) override;

private:
  rpgm::RecordChanges<Item> m_changes;
  std::vector<Item> m_items;
};
