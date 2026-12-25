#pragma once
#include "Database/EditStamp.hpp"
#include "Database/Globals.hpp"
#include "Utils/SignalSlot.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>

/**
 * Records the current value of a field before a setter changes it, so restoreOriginal() can put it back. Only the
 * first change after the last acceptChanges() is recorded.
 */
#define MODIFIABLE_SET_OLD_VALUE(name)                                                                                                                                                                 \
  do {                                                                                                                                                                                                 \
    if (!m_old##name && !signalsDisabled()) {                                                                                                                                                          \
      m_old##name = m_##name;                                                                                                                                                                          \
    }                                                                                                                                                                                                  \
  } while (0)

/**
 * Puts a field recorded with MODIFIABLE_SET_OLD_VALUE back, for restoreValues().
 */
#define MODIFIABLE_RESTORE_ORIGINAL_VALUE(name)                                                                                                                                                        \
  do {                                                                                                                                                                                                 \
    if (m_old##name) {                                                                                                                                                                                 \
      m_##name = std::move(*m_old##name);                                                                                                                                                              \
      m_old##name.reset();                                                                                                                                                                             \
    }                                                                                                                                                                                                  \
  } while (0)

/**
 * Forgets a field recorded with MODIFIABLE_SET_OLD_VALUE, for acceptValues().
 */
#define MODIFIABLE_ACCEPT_VALUE(name) m_old##name.reset()

/**
 * Base of everything in the database that can be edited, keeping track of what changed.
 *
 * There are two levels of changes:
 *
 * - Edits made since the last acceptChanges(). A dialog editing an object in place calls acceptChanges() when it's
 *   confirmed and restoreOriginal() when it's cancelled to put the values from before the edits back.
 * - Changes since the object was loaded or last saved, which isModified() reports. This is what the editor shows as
 *   unsaved, and it's cleared by markSaved() once the object has been written out.
 *
 * Objects that own other objects (an actor its traits, a list its entries) report them in forEachChild(), so all of
 * the above covers the children too.
 */
class IModifiable {
public:
  IModifiable() = default;
  IModifiable(const IModifiable&) = default;
  IModifiable& operator=(const IModifiable&) = default;
  IModifiable(IModifiable&&) noexcept = default;
  IModifiable& operator=(IModifiable&&) noexcept = default;
  virtual ~IModifiable() = default;

  /**
   * Whether this object or any of its children changed since it was loaded or last saved.
   */
  [[nodiscard]] bool isModified() const;

  /**
   * Whether this object or any of its children has edits restoreOriginal() would undo.
   */
  [[nodiscard]] bool hasPendingChanges() const;

  /**
   * Records that this object was edited. Setters call this after changing a value, it fires modified() and
   * anyModified().
   */
  void setModified();

  /**
   * Keeps the edits made since the last acceptChanges(), so restoreOriginal() no longer undoes them. They still count as
   * unsaved.
   */
  void acceptChanges();

  /**
   * Undoes the edits made since the last acceptChanges().
   */
  void restoreOriginal();

  /**
   * Marks this object and its children as saved, accepting any pending edits.
   *
   * Saves are written in the background from a snapshot, so @p savedAt is the EditStamp::current() the snapshot was
   * taken at. Objects edited after it keep their unsaved state, those edits aren't in what was written.
   */
  void markSaved(std::uint64_t savedAt = EditStamp::current());

  bool signalsDisabled() const {
    return m_signalsDisabled || EditStamp::loading();
  }

  void disableSignals() {
    m_signalsDisabled = true;
  }

  void enableSignals() {
    m_signalsDisabled = false;
  }

  virtual std::map<int, bool> isConditionalReference(int targetId, SearchType type) const {
    return {};
  }

  virtual bool hasReference(int targetId, SearchType type) {
    return false;
  }

  virtual bool setReference(int targetId, int newId, SearchType type) {
    return false;
  }

  virtual bool hasStringReference(const std::string& text, SearchType type) {
    return false;
  }

  virtual bool setStringReference(const std::string& replaceStr, const std::string& text, SearchType type) {
    return false;
  }

  /**
   * Fired whenever this object is edited.
   */
  rpgmutils::signal<void(IModifiable*)>& modified();

  /**
   * Fired whenever any object is edited, for things that need to know about every change, such as the editor marking
   * the project as unsaved. It also fires for objects that aren't part of the database, so listeners should check
   * isModified() on what they care about rather than assume.
   */
  static rpgmutils::signal<void(IModifiable*)>& anyModified();

protected:
  /**
   * Calls @p visit for each object this one owns. Overridden by objects with children.
   */
  virtual void forEachChild(const std::function<void(IModifiable&)>& visit) {}

  void forEachChild(const std::function<void(const IModifiable&)>& visit) const;

  /**
   * Calls @p visit for each IModifiable in @p children, for implementing forEachChild(). Each child can be an
   * IModifiable, an optional or pointer to one, or a container of any of these, empty optionals and null pointers are
   * skipped.
   */
  template <typename... Children>
  static void visitChildren(const std::function<void(IModifiable&)>& visit, Children&... children) {
    (visitChild(visit, children), ...);
  }

  /**
   * Forgets the old values of the object's own fields, called by acceptChanges().
   */
  virtual void acceptValues() {}

  /**
   * Puts the old values of the object's own fields back, called by restoreOriginal().
   */
  virtual void restoreValues() {}

  /**
   * Whether the object has changes it doesn't record with setModified(), such as edits to a TrackedVector.
   */
  [[nodiscard]] virtual bool hasUntrackedChanges() const {
    return false;
  }

  /**
   * Clears the changes hasUntrackedChanges() reports that were made up to @p savedAt, called by markSaved().
   */
  virtual void clearUntrackedChanges(std::uint64_t savedAt) {}

private:
  template <typename T>
  static void visitChild(const std::function<void(IModifiable&)>& visit, T& child) {
    using Type = std::remove_cv_t<T>;
    if constexpr (std::is_base_of_v<IModifiable, Type>) {
      visit(child);
    } else if constexpr (
        requires {
          child.has_value();
          *child;
        } ||
        requires {
          child.get();
          *child;
        }) {
      if (child) {
        visitChild(visit, *child);
      }
    } else {
      // Iterating as const, a TrackedVector marks itself as changed when handed out mutable iterators
      for (auto& element : std::as_const(child)) {
        visitChild(visit, const_cast<std::remove_const_t<std::remove_reference_t<decltype(element)>>&>(element));
      }
    }
  }

  std::optional<rpgmutils::signal<void(IModifiable*)>> m_modifiedSignal;
  // Edits since the last acceptChanges()
  bool m_hasPendingChanges{false};
  // Accepted edits since the last save
  bool m_hasUnsavedChanges{false};
  // When the object was last edited, see EditStamp
  std::uint64_t m_lastEdit{0};
  bool m_signalsDisabled{false};
};
