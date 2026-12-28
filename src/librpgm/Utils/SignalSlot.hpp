#pragma once

#include <utility>

// A host header may define rpgmutils::signal<Signature> or alias its own template.
// Match the connection, fire, copy and move semantics documented below.
#ifdef RPGM_SIGNAL_HEADER
#include RPGM_SIGNAL_HEADER // IWYU pragma: export
#else
#include <cstddef>
#include <vector>

namespace rpgmutils {

template <typename Signature>
class signal;

/**
 * A minimal signal for connecting member functions, replacing nano-signal-slot.
 *
 * - Firing walks the connections in place, without copying or allocating.
 * - Connections can be added and removed from a slot while the signal fires. Removed connections are skipped right
 *   away and erased once the signal is done.
 * - A signal doesn't fire again from one of its own slots. That would recurse, usually forever, when a slot edits the
 *   object whose change it's reacting to, so the nested fire is dropped instead.
 * - Copying a signal doesn't copy its connections, they belong to the object the signal is part of. Moving one moves
 *   them along with the object.
 *
 * Connections don't keep track of their receivers, a receiver that can go away before the signal has to disconnect
 * itself.
 */
template <typename... Args>
class signal<void(Args...)> {
public:
  signal() = default;

  signal(const signal&) {}

  signal& operator=(const signal& other) {
    if (this != &other) {
      m_slots.clear();
    }

    return *this;
  }

  signal(signal&& other) noexcept
  : m_slots(std::move(other.m_slots)) {}

  signal& operator=(signal&& other) noexcept {
    m_slots = std::move(other.m_slots);
    return *this;
  }

  /**
   * Calls @p Method on @p instance whenever the signal fires. Connecting the same method and instance twice does
   * nothing.
   */
  template <auto Method, typename T>
  void connect(T* instance) {
    const Slot slot{instance, &call<Method, T>};
    for (const Slot& existing : m_slots) {
      if (existing == slot) {
        return;
      }
    }

    m_slots.push_back(slot);
  }

  template <auto Method, typename T>
  void disconnect(T* instance) {
    remove([slot = Slot{instance, &call<Method, T>}](const Slot& existing) {
      return existing == slot;
    });
  }

  /**
   * Disconnects everything connected to @p instance.
   */
  void disconnect(const void* instance) {
    remove([instance](const Slot& existing) {
      return existing.instance == instance;
    });
  }

  void fire(Args... args) {
    if (m_firing) {
      return;
    }

    FiringScope scope(*this);
    // Slots connected while firing are called too, so check the size every time
    for (std::size_t i = 0; i < m_slots.size(); ++i) {
      const Slot slot = m_slots[i];
      if (slot.function) {
        slot.function(slot.instance, args...);
      }
    }
  }

  [[nodiscard]] bool is_empty() const {
    return m_slots.empty();
  }

private:
  using Function = void (*)(void*, Args...);

  struct Slot {
    void* instance;
    Function function;
    bool operator==(const Slot&) const = default;
  };

  template <auto Method, typename T>
  static void call(void* instance, Args... args) {
    (static_cast<T*>(instance)->*Method)(args...);
  }

  // Ends firing even if a slot throws, and erases what was disconnected meanwhile
  struct FiringScope {
    explicit FiringScope(signal& signal)
    : m_signal(signal) {
      m_signal.m_firing = true;
    }

    ~FiringScope() {
      m_signal.m_firing = false;
      if (m_signal.m_hasRemovedSlots) {
        std::erase_if(m_signal.m_slots, [](const Slot& slot) {
          return slot.function == nullptr;
        });

        m_signal.m_hasRemovedSlots = false;
      }
    }

    FiringScope(const FiringScope&) = delete;
    FiringScope& operator=(const FiringScope&) = delete;

    signal& m_signal;
  };

  template <typename Predicate>
  void remove(Predicate&& predicate) {
    if (!m_firing) {
      std::erase_if(m_slots, predicate);
      return;
    }

    // Erasing now would shift the slots fire() hasn't reached yet
    for (Slot& slot : m_slots) {
      if (slot.function && predicate(slot)) {
        slot.function = nullptr;
        m_hasRemovedSlots = true;
      }
    }
  }

  std::vector<Slot> m_slots;
  bool m_firing{false};
  bool m_hasRemovedSlots{false};
};

} // namespace rpgmutils
#endif

template <typename Signal, typename... Args>
void emit_signal(Signal& signal, Args&&... args) {
  signal.fire(std::forward<Args>(args)...);
}
