#include "Database/Class.hpp"
#include "Database/ClassCurves.hpp"
#include "Database/ClassLearnings.hpp"
#include <nlohmann/json.hpp>
#include <utility>

int Class::Learning::level() const {
  return m_level;
}

void Class::Learning::setLevel(const int level) {
  MODIFIABLE_SET_OLD_VALUE(level);
  m_level = level;
  if (!signalsDisabled()) {
    emit_signal(levelModified(), this, level);
  }

  setModified();
}

const std::string& Class::Learning::note() const {
  return m_note;
}

void Class::Learning::setNote(const std::string& note) {
  MODIFIABLE_SET_OLD_VALUE(note);
  m_note = note;
  if (!signalsDisabled()) {
    emit_signal(noteModified(), this, note);
  }

  setModified();
}

int Class::Learning::skillId() const {
  return m_skillId;
}

void Class::Learning::setSkillId(const int skillId) {
  MODIFIABLE_SET_OLD_VALUE(skillId);
  m_skillId = skillId;
  if (!signalsDisabled()) {
    emit_signal(skillIdModified(), this, skillId);
  }

  setModified();
}

void Class::Learning::acceptValues() {
  MODIFIABLE_ACCEPT_VALUE(level);
  MODIFIABLE_ACCEPT_VALUE(note);
  MODIFIABLE_ACCEPT_VALUE(skillId);
}

void Class::Learning::restoreValues() {
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(level);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(note);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(skillId);
}

rpgmutils::signal<void(Class::Learning*, int)>& Class::Learning::levelModified() {
  if (!m_levelModified) {
    m_levelModified.emplace();
  }

  return *m_levelModified;
}

rpgmutils::signal<void(Class::Learning*, const std::string&)>& Class::Learning::noteModified() {
  if (!m_noteModified) {
    m_noteModified.emplace();
  }

  return *m_noteModified;
}

rpgmutils::signal<void(Class::Learning*, int)>& Class::Learning::skillIdModified() {
  if (!m_skillIdModified) {
    m_skillIdModified.emplace();
  }

  return *m_skillIdModified;
}

int Class::id() const {
  return m_id;
}

void Class::setId(const int id) {
  MODIFIABLE_SET_OLD_VALUE(id);
  m_id = id;
  if (!signalsDisabled()) {
    emit_signal(idModified(), this, id);
  }

  setModified();
}

const std::array<int, 4>& Class::expParams() const {
  return m_expParams;
}

void Class::setExpParams(const std::array<int, 4>& expParams) {
  MODIFIABLE_SET_OLD_VALUE(expParams);
  m_expParams = expParams;
  if (!signalsDisabled()) {
    emit_signal(expParamsModified(), this, expParams);
  }

  setModified();
}

void Class::setExpParam(const int index, const int value) {
  if (index < 0 || static_cast<size_t>(index) >= m_expParams.size()) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(expParams);
  m_expParams[index] = value;
  if (!signalsDisabled()) {
    emit_signal(expParamModified(), this, index, value);
  }

  setModified();
}

std::vector<Trait>& Class::traits() {
  return m_traits;
}

const std::vector<Trait>& Class::traits() const {
  return m_traits;
}

void Class::setTraits(const std::vector<Trait>& traits) {
  MODIFIABLE_SET_OLD_VALUE(traits);
  m_traits = traits;
  if (!signalsDisabled()) {
    emit_signal(traitsModified(), this, traits);
  }

  setModified();
}

const std::vector<Class::Learning>& Class::learnings() const {
  return m_learnings;
}

void Class::setLearnings(const std::vector<Learning>& learnings) {
  MODIFIABLE_SET_OLD_VALUE(learnings);
  m_learnings = learnings;
  if (!signalsDisabled()) {
    emit_signal(learningsModified(), this, learnings);
  }

  setModified();
}

const std::string& Class::name() const {
  return m_name;
}

void Class::setName(const std::string& name) {
  MODIFIABLE_SET_OLD_VALUE(name);
  m_name = name;
  if (!signalsDisabled()) {
    emit_signal(nameModified(), this, name);
  }

  setModified();
}

const std::string& Class::note() const {
  return m_note;
}

void Class::setNote(const std::string& note) {
  MODIFIABLE_SET_OLD_VALUE(note);
  m_note = note;
  if (!signalsDisabled()) {
    emit_signal(noteModified(), this, note);
  }

  setModified();
}

[[nodiscard]] const std::array<std::array<int, 99>, 8>& Class::params() const {
  return m_params;
}

void Class::setParams(const std::array<std::array<int, 99>, 8>& params) {
  MODIFIABLE_SET_OLD_VALUE(params);
  m_params = params;
  if (!signalsDisabled()) {
    emit_signal(paramsModified(), this, params);
  }

  setModified();
}

bool Class::isValid() const {
  return m_isValid;
}

void Class::setValid(const bool isValid) {
  m_isValid = isValid;
}

void Class::forEachChild(const std::function<void(IModifiable&)>& visit) {
  visitChildren(visit, m_traits, m_learnings);
}

void Class::acceptValues() {
  MODIFIABLE_ACCEPT_VALUE(id);
  MODIFIABLE_ACCEPT_VALUE(expParams);
  MODIFIABLE_ACCEPT_VALUE(traits);
  MODIFIABLE_ACCEPT_VALUE(learnings);
  MODIFIABLE_ACCEPT_VALUE(name);
  MODIFIABLE_ACCEPT_VALUE(note);
  MODIFIABLE_ACCEPT_VALUE(params);
}

void Class::restoreValues() {
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(id);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(expParams);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(traits);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(learnings);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(name);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(note);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(params);
}

rpgmutils::signal<void(Class*, int)>& Class::idModified() {
  if (!m_idModified) {
    m_idModified.emplace();
  }

  return *m_idModified;
}

rpgmutils::signal<void(Class*, const std::array<int, 4>&)>& Class::expParamsModified() {
  if (!m_expParamsModified) {
    m_expParamsModified.emplace();
  }

  return *m_expParamsModified;
}

rpgmutils::signal<void(Class*, int, int)>& Class::expParamModified() {
  if (!m_expParamModified) {
    m_expParamModified.emplace();
  }

  return *m_expParamModified;
}

rpgmutils::signal<void(Class*, const std::vector<Trait>&)>& Class::traitsModified() {
  if (!m_traitsModified) {
    m_traitsModified.emplace();
  }

  return *m_traitsModified;
}

rpgmutils::signal<void(Class*, const std::vector<Class::Learning>&)>& Class::learningsModified() {
  if (!m_learningsModified) {
    m_learningsModified.emplace();
  }

  return *m_learningsModified;
}

rpgmutils::signal<void(Class*, const std::string&)>& Class::nameModified() {
  if (!m_nameModified) {
    m_nameModified.emplace();
  }

  return *m_nameModified;
}

rpgmutils::signal<void(Class*, const std::string&)>& Class::noteModified() {
  if (!m_noteModified) {
    m_noteModified.emplace();
  }

  return *m_noteModified;
}

rpgmutils::signal<void(Class*, const std::array<std::array<int, 99>, 8>&)>& Class::paramsModified() {
  if (!m_paramsModified) {
    m_paramsModified.emplace();
  }

  return *m_paramsModified;
}

void to_json(nlohmann::ordered_json& to, const Class::Learning& learning) {
  to = {
      {"level", learning.m_level},
      {"note", learning.m_note},
      {"skillId", learning.m_skillId},
  };
}

void from_json(const nlohmann::ordered_json& from, Class::Learning& learning) {
  learning.m_level = rpgm::ClassLearnings::number(from, "level", learning.m_level);
  learning.m_skillId = rpgm::ClassLearnings::number(from, "skillId", learning.m_skillId);
  if (const auto note = from.find("note"); note != from.end() && note->is_string()) {
    note->get_to(learning.m_note);
  }
}

void to_json(nlohmann::ordered_json& to, const Class& cls) {
  auto curves = cls.m_sourceParams;
  if (!curves.is_array()) {
    curves = nlohmann::ordered_json::array();
    auto& rows = curves.get_ref<nlohmann::ordered_json::array_t&>();
    const nlohmann::ordered_json::array_t row(cls.m_params.front().size() + 1, 0);
    rows.resize(cls.m_params.size(), row);
  }

  curves = rpgm::curves::writeParameters(std::move(curves), cls.m_params);
  auto experience = rpgm::curves::writeExperience(cls.m_sourceExperience, cls.m_expParams);
  to = {
      {"id", cls.m_id}, {"expParams", std::move(experience)}, {"traits", cls.m_traits}, {"learnings", cls.m_learnings}, {"name", cls.m_name}, {"note", cls.m_note}, {"params", std::move(curves)},
  };
}

void from_json(const nlohmann::ordered_json& from, Class& cls) {
  cls.m_id = from.value("id", cls.m_id);
  if (const auto exp = from.find("expParams"); exp != from.end() && exp->is_array()) {
    cls.m_sourceExperience = *exp;
    cls.m_expParams = rpgm::curves::experience(*exp);
  }

  cls.m_traits = from.value("traits", cls.m_traits);
  cls.m_learnings = from.value("learnings", cls.m_learnings);
  cls.m_name = from.value("name", cls.m_name);
  cls.m_note = from.value("note", cls.m_note);
  if (const auto params = from.find("params"); params != from.end() && params->is_array()) {
    cls.m_sourceParams = *params;
    cls.m_params = rpgm::curves::parameters(*params);
  }
}
