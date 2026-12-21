#pragma once

#include "Database/CommonEvent.hpp"
#include "Database/RecordChanges.hpp"

class CommonEvents final : public IModifiable {
public:
  CommonEvents() {
    m_events.emplace_back();
  }

  std::vector<std::optional<CommonEvent>>& events() {
    return m_events;
  }

  const std::vector<std::optional<CommonEvent>>& events() const {
    return m_events;
  }

  [[nodiscard]] CommonEvent* event(const int id) {
    for (auto& event : m_events) {
      if (event && event->id() == id) {
        return &event.value();
      }
    }

    return nullptr;
  }

  [[nodiscard]] const CommonEvent* event(const int id) const {
    for (const auto& event : m_events) {
      if (event && event->id() == id) {
        return &event.value();
      }
    }

    return nullptr;
  }

  int count() const {
    return m_events.empty() ? 0 : static_cast<int>(m_events.size() - 1);
  }

  void resize(int newSize) {
    if (m_changes.resize(m_events, newSize, !signalsDisabled(), [](auto& entry, int id) {
          auto& event = entry.emplace();
          event.setId(id);
          event.commands().push_back(std::make_shared<EventDummy>());
        })) {
      setModified();
    }
  }

  void swapReference(int targetId, int newId) {
    if (targetId <= 0 || newId <= 0 || targetId > count() || newId > count() || targetId == newId) {
      return;
    }

    auto& first = m_events[targetId];
    auto& second = m_events[newId];
    if (!first && !second) {
      return;
    }

    if (!signalsDisabled()) {
      m_changes.remember(m_events, targetId);
      m_changes.remember(m_events, newId);
    }

    // A vacant slot moves with its counterpart. Slot zero stays empty.
    std::swap(first, second);
    if (first) {
      first->setId(targetId);
    }

    if (second) {
      second->setId(newId);
    }

    setModified();
  }

  [[nodiscard]] bool isUpdating() const {
    return m_isUpdating;
  }

  void setUpdate(bool update) {
    m_isUpdating = update;
  }

protected:
  void acceptValues() override {
    m_changes.accept();
  }

  void restoreValues() override {
    m_changes.restore(m_events);
  }

  void forEachChild(const std::function<void(IModifiable&)>& visit) override;

private:
  rpgm::RecordChanges<std::optional<CommonEvent>> m_changes;
  std::vector<std::optional<CommonEvent>> m_events;
  bool m_isUpdating{false};
};
