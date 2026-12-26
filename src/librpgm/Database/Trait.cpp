#include "Database/Trait.hpp"

void to_json(nlohmann::ordered_json& j, const Trait& t) {
  j = {
      {"code", t.m_code},
      {"dataId", t.m_dataId},
      {"value", t.m_value},
  };
}

void from_json(const nlohmann::ordered_json& j, Trait& t) {
  t.m_code = j.value("code", t.m_code);
  t.m_dataId = j.value("dataId", t.m_dataId);
  t.m_value = j.value("value", t.m_value);
}

TraitCode Trait::code() const {
  return m_code;
}

void Trait::setCode(const TraitCode code) {
  MODIFIABLE_SET_OLD_VALUE(code);
  m_code = code;
  if (!signalsDisabled()) {
    emit_signal(codeModified(), this, code);
  }
  setModified();
}

[[nodiscard]] int Trait::dataId() const {
  return m_dataId;
}

void Trait::setDataId(const int dataId) {
  MODIFIABLE_SET_OLD_VALUE(dataId);
  m_dataId = dataId;
  if (!signalsDisabled()) {
    emit_signal(dataIdModified(), this, dataId);
  }
  setModified();
}

[[nodiscard]] double Trait::value() const {
  return m_value;
}

void Trait::setValue(const double value) {
  MODIFIABLE_SET_OLD_VALUE(value);
  m_value = value;
  if (!signalsDisabled()) {
    emit_signal(valueModified(), this, value);
  }
  setModified();
}

void Trait::acceptValues() {
  MODIFIABLE_ACCEPT_VALUE(code);
  MODIFIABLE_ACCEPT_VALUE(dataId);
  MODIFIABLE_ACCEPT_VALUE(value);
}

void Trait::restoreValues() {
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(code);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(dataId);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(value);
}

rpgmutils::signal<void(Trait*, TraitCode)>& Trait::codeModified() {
  if (!m_codeModified) {
    m_codeModified.emplace();
  }
  return *m_codeModified;
}

rpgmutils::signal<void(Trait*, int)>& Trait::dataIdModified() {
  if (!m_dataIdModified) {
    m_dataIdModified.emplace();
  }
  return *m_dataIdModified;
}

rpgmutils::signal<void(Trait*, double)>& Trait::valueModified() {
  if (!m_valueModified) {
    m_valueModified.emplace();
  }
  return *m_valueModified;
}

bool Trait::hasReference(int targetId, SearchType type) {
  if (!targetId || dataId() != targetId) {
    return false;
  }
  switch (code()) {
  case TraitCode::State_Rate:
  case TraitCode::State_Resist:
  case TraitCode::Attack_State:
    return type == SearchType::State;
  case TraitCode::Attack_Skill:
  case TraitCode::Add_Skill:
  case TraitCode::Seal_Skill:
    return type == SearchType::Skill;
  default:
    return false;
  }
}

bool Trait::setReference(int targetId, int newId, SearchType type) {
  if (targetId == newId || !hasReference(targetId, type)) {
    return false;
  }
  setDataId(newId);
  return true;
}
