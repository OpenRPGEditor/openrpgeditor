#include "Database/IModifiable.hpp"

void IModifiable::forEachChild(const std::function<void(const IModifiable&)>& visit) const {
  // Visiting doesn't change anything, the non-const overload is only non-const so it can serve both
  const_cast<IModifiable*>(this)->forEachChild([&visit](IModifiable& child) {
    visit(child);
  });
}

bool IModifiable::isModified() const {
  if (m_hasPendingChanges || m_hasUnsavedChanges || hasUntrackedChanges()) {
    return true;
  }

  bool modified = false;
  forEachChild([&modified](const IModifiable& child) {
    modified = modified || child.isModified();
  });

  return modified;
}

bool IModifiable::hasPendingChanges() const {
  if (m_hasPendingChanges) {
    return true;
  }

  bool pending = false;
  forEachChild([&pending](const IModifiable& child) {
    pending = pending || child.hasPendingChanges();
  });

  return pending;
}

void IModifiable::setModified() {
  // Signals are disabled while an object is being loaded or set up, which isn't an edit, the same way
  // MODIFIABLE_SET_OLD_VALUE doesn't record an original value then
  if (signalsDisabled()) {
    return;
  }

  m_hasPendingChanges = true;
  m_lastEdit = EditStamp::next();
  emit_signal(modified(), this);
  emit_signal(anyModified(), this);
}

void IModifiable::acceptChanges() {
  forEachChild([](IModifiable& child) {
    child.acceptChanges();
  });

  acceptValues();
  m_hasUnsavedChanges = m_hasUnsavedChanges || m_hasPendingChanges;
  m_hasPendingChanges = false;
}

void IModifiable::restoreOriginal() {
  // Children first, the object's own values may replace them wholesale
  forEachChild([](IModifiable& child) {
    child.restoreOriginal();
  });

  restoreValues();
  m_hasPendingChanges = false;
}

void IModifiable::markSaved(const std::uint64_t savedAt) {
  forEachChild([savedAt](IModifiable& child) {
    child.markSaved(savedAt);
  });

  clearUntrackedChanges(savedAt);
  if (m_lastEdit > savedAt) {
    return;
  }

  acceptValues();
  m_hasPendingChanges = false;
  m_hasUnsavedChanges = false;
}

rpgmutils::signal<void(IModifiable*)>& IModifiable::modified() {
  if (!m_modifiedSignal) {
    m_modifiedSignal.emplace();
  }

  return *m_modifiedSignal;
}

rpgmutils::signal<void(IModifiable*)>& IModifiable::anyModified() {
  static rpgmutils::signal<void(IModifiable*)> signal;
  return signal;
}
