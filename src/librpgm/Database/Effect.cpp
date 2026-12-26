#include "Database/Effect.hpp"

EffectCode Effect::code() const {
  return m_code;
}

void Effect::setCode(const EffectCode code) {
  MODIFIABLE_SET_OLD_VALUE(code);
  m_code = code;
  if (!signalsDisabled()) {
    emit_signal(codeModified(), this, code);
  }
  setModified();
}

int Effect::dataId() const {
  return m_dataId;
}

void Effect::setDataId(const int dataId) {
  MODIFIABLE_SET_OLD_VALUE(dataId);
  m_dataId = dataId;
  if (!signalsDisabled()) {
    emit_signal(dataIdModified(), this, m_dataId);
  }
  setModified();
}

float Effect::value1() const {
  return m_value1;
}

void Effect::setValue1(const float value1) {
  MODIFIABLE_SET_OLD_VALUE(value1);
  m_value1 = value1;
  if (!signalsDisabled()) {
    emit_signal(value1Modified(), this, m_value1);
  }
  setModified();
}

int Effect::value2() const {
  return m_value2;
}

void Effect::setValue2(const int value2) {
  MODIFIABLE_SET_OLD_VALUE(value2);
  m_value2 = value2;
  if (!signalsDisabled()) {
    emit_signal(value2Modified(), this, m_value2);
  }
  setModified();
}

void Effect::acceptValues() {
  MODIFIABLE_ACCEPT_VALUE(code);
  MODIFIABLE_ACCEPT_VALUE(dataId);
  MODIFIABLE_ACCEPT_VALUE(value1);
  MODIFIABLE_ACCEPT_VALUE(value2);
}

void Effect::restoreValues() {
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(code);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(dataId);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(value1);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(value2);
}

rpgmutils::signal<void(Effect*, EffectCode)>& Effect::codeModified() {
  if (!m_codeModified) {
    m_codeModified.emplace();
  }
  return *m_codeModified;
}

rpgmutils::signal<void(Effect*, int)>& Effect::dataIdModified() {
  if (!m_dataIdModified) {
    m_dataIdModified.emplace();
  }
  return *m_dataIdModified;
}

rpgmutils::signal<void(Effect*, float)>& Effect::value1Modified() {
  if (!m_value1Modified) {
    m_value1Modified.emplace();
  }
  return *m_value1Modified;
}

rpgmutils::signal<void(Effect*, int)>& Effect::value2Modified() {
  if (!m_value2Modified) {
    m_value2Modified.emplace();
  }
  return *m_value2Modified;
}

void to_json(nlohmann::ordered_json& to, const Effect& effect) {
  to = {
      {"code", effect.m_code},
      {"dataId", effect.m_dataId},
      {"value1", effect.m_value1},
      {"value2", effect.m_value2},
  };
}

void from_json(const nlohmann::ordered_json& from, Effect& effect) {
  effect.m_code = from.value("code", effect.m_code);
  effect.m_dataId = from.value("dataId", effect.m_dataId);
  effect.m_value1 = from.value("value1", effect.m_value1);
  effect.m_value2 = from.value("value2", effect.m_value2);
}

bool Effect::hasReference(int targetId, SearchType type) {
  if (!targetId || dataId() != targetId) {
    return false;
  }
  switch (code()) {
  case EffectCode::Common_Event:
    return type == SearchType::CommonEvent;
  case EffectCode::Learn_Skill:
    return type == SearchType::Skill;
  case EffectCode::Add_State:
  case EffectCode::Remove_State:
    return type == SearchType::State;
  default:
    return false;
  }
}

bool Effect::setReference(int targetId, int newId, SearchType type) {
  if (targetId == newId || !hasReference(targetId, type)) {
    return false;
  }
  setDataId(newId);
  return true;
}
