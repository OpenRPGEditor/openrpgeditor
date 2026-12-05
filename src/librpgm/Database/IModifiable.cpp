#include "Database/IModifiable.hpp"

IModifiable::IModifiable(const IModifiable& other)
: m_hasPendingChanges(other.m_hasPendingChanges)
, m_hasUnsavedChanges(other.m_hasUnsavedChanges)
, m_signalsDisabled(other.m_signalsDisabled) {}

IModifiable& IModifiable::operator=(const IModifiable& other) {
  m_hasPendingChanges = other.m_hasPendingChanges;
  m_hasUnsavedChanges = other.m_hasUnsavedChanges;
  m_signalsDisabled = other.m_signalsDisabled;
  return *this;
}

IModifiable::IModifiable(IModifiable&& other) noexcept
: m_hasPendingChanges(other.m_hasPendingChanges)
, m_hasUnsavedChanges(other.m_hasUnsavedChanges)
, m_signalsDisabled(other.m_signalsDisabled) {}

IModifiable& IModifiable::operator=(IModifiable&& other) noexcept {
  m_hasPendingChanges = other.m_hasPendingChanges;
  m_hasUnsavedChanges = other.m_hasUnsavedChanges;
  m_signalsDisabled = other.m_signalsDisabled;
  return *this;
}

void IModifiable::forEachChild(const std::function<void(const IModifiable&)>& visit) const {
  // Visiting doesn't change anything, the non-const overload is only non-const so it can serve both
  const_cast<IModifiable*>(this)->forEachChild([&visit](IModifiable& child) { visit(child); });
}

bool IModifiable::isModified() const {
  if (m_hasPendingChanges || m_hasUnsavedChanges || hasUntrackedChanges()) {
    return true;
  }
  bool modified = false;
  forEachChild([&modified](const IModifiable& child) { modified = modified || child.isModified(); });
  return modified;
}

bool IModifiable::hasPendingChanges() const {
  if (m_hasPendingChanges) {
    return true;
  }
  bool pending = false;
  forEachChild([&pending](const IModifiable& child) { pending = pending || child.hasPendingChanges(); });
  return pending;
}

void IModifiable::setModified() {
  m_hasPendingChanges = true;
  if (!signalsDisabled()) {
    emit_signal(modified(), this);
    emit_signal(anyModified(), this);
  }
}

void IModifiable::acceptChanges() {
  forEachChild([](IModifiable& child) { child.acceptChanges(); });
  acceptValues();
  m_hasUnsavedChanges = m_hasUnsavedChanges || m_hasPendingChanges;
  m_hasPendingChanges = false;
}

void IModifiable::restoreOriginal() {
  // Children first, the object's own values may replace them wholesale
  forEachChild([](IModifiable& child) { child.restoreOriginal(); });
  restoreValues();
  m_hasPendingChanges = false;
}

void IModifiable::markSaved() {
  forEachChild([](IModifiable& child) { child.markSaved(); });
  acceptValues();
  clearUntrackedChanges();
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
