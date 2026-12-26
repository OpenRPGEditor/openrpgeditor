#include "Database/Troop.hpp"
#include "Database/CommandParser.hpp"
#include "Database/EditStamp.hpp"
#include "Database/IModifiable.hpp"
#include "Utils/SignalSlot.hpp"
#include <nlohmann/json.hpp>
#include <utility>

int Troop::Member::enemyId() const {
  return m_enemyId;
}

void Troop::Member::setEnemyId(int value) {
  if (m_enemyId == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(enemyId);
  m_enemyId = value;
  if (!signalsDisabled()) {
    emit_signal(enemyIdModified(), this, value);
  }

  setModified();
}

int Troop::Member::x() const {
  return m_x;
}

void Troop::Member::setX(int value) {
  if (m_x == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(x);
  m_x = value;
  if (!signalsDisabled()) {
    emit_signal(xModified(), this, value);
  }

  setModified();
}

int Troop::Member::y() const {
  return m_y;
}

void Troop::Member::setY(int value) {
  if (m_y == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(y);
  m_y = value;
  if (!signalsDisabled()) {
    emit_signal(yModified(), this, value);
  }

  setModified();
}

bool Troop::Member::hidden() const {
  return m_hidden;
}

void Troop::Member::setHidden(bool value) {
  if (m_hidden == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(hidden);
  m_hidden = value;
  if (!signalsDisabled()) {
    emit_signal(hiddenModified(), this, value);
  }

  setModified();
}

void Troop::Member::acceptValues() {
  MODIFIABLE_ACCEPT_VALUE(enemyId);
  MODIFIABLE_ACCEPT_VALUE(x);
  MODIFIABLE_ACCEPT_VALUE(y);
  MODIFIABLE_ACCEPT_VALUE(hidden);
}

void Troop::Member::restoreValues() {
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(enemyId);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(x);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(y);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(hidden);
}

rpgmutils::signal<void(Troop::Member*, int)>& Troop::Member::enemyIdModified() {
  if (!m_enemyIdModified) {
    m_enemyIdModified.emplace();
  }

  return *m_enemyIdModified;
}

rpgmutils::signal<void(Troop::Member*, int)>& Troop::Member::xModified() {
  if (!m_xModified) {
    m_xModified.emplace();
  }

  return *m_xModified;
}

rpgmutils::signal<void(Troop::Member*, int)>& Troop::Member::yModified() {
  if (!m_yModified) {
    m_yModified.emplace();
  }

  return *m_yModified;
}

rpgmutils::signal<void(Troop::Member*, bool)>& Troop::Member::hiddenModified() {
  if (!m_hiddenModified) {
    m_hiddenModified.emplace();
  }

  return *m_hiddenModified;
}

int Troop::Conditions::actorHp() const {
  return m_actorHp;
}

void Troop::Conditions::setActorHp(int value) {
  if (m_actorHp == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(actorHp);
  m_actorHp = value;
  if (!signalsDisabled()) {
    emit_signal(actorHpModified(), this, value);
  }

  setModified();
}

int Troop::Conditions::actorId() const {
  return m_actorId;
}

void Troop::Conditions::setActorId(int value) {
  if (m_actorId == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(actorId);
  m_actorId = value;
  if (!signalsDisabled()) {
    emit_signal(actorIdModified(), this, value);
  }

  setModified();
}

bool Troop::Conditions::actorValid() const {
  return m_actorValid;
}

void Troop::Conditions::setActorValid(const bool value) {
  if (m_actorValid == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(actorValid);
  m_actorValid = value;
  if (!signalsDisabled()) {
    emit_signal(actorValidModified(), this, value);
  }

  setModified();
}

int Troop::Conditions::enemyIndex() const {
  return m_enemyIndex;
}

void Troop::Conditions::setEnemyIndex(const int value) {
  if (m_enemyIndex == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(enemyIndex);
  m_enemyIndex = value;
  if (!signalsDisabled()) {
    emit_signal(enemyIndexModified(), this, value);
  }

  setModified();
}

int Troop::Conditions::enemyHp() const {
  return m_enemyHp;
}

void Troop::Conditions::setEnemyHp(const int value) {
  if (m_enemyHp == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(enemyHp);
  m_enemyHp = value;
  if (!signalsDisabled()) {
    emit_signal(enemyHpModified(), this, value);
  }

  setModified();
}

bool Troop::Conditions::enemyValid() const {
  return m_enemyValid;
}

void Troop::Conditions::setEnemyValid(const bool value) {
  if (m_enemyValid == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(enemyValid);
  m_enemyValid = value;
  if (!signalsDisabled()) {
    emit_signal(enemyValidModified(), this, value);
  }

  setModified();
}

int Troop::Conditions::switchId() const {
  return m_switchId;
}

void Troop::Conditions::setSwitchId(const int value) {
  if (m_switchId == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(switchId);
  m_switchId = value;
  if (!signalsDisabled()) {
    emit_signal(switchIdModified(), this, value);
  }

  setModified();
}

bool Troop::Conditions::switchValid() const {
  return m_switchValid;
}

void Troop::Conditions::setSwitchValid(const bool value) {
  if (m_switchValid == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(switchValid);
  m_switchValid = value;
  if (!signalsDisabled()) {
    emit_signal(switchValidModified(), this, value);
  }

  setModified();
}

int Troop::Conditions::turnA() const {
  return m_turnA;
}

void Troop::Conditions::setTurnA(const int value) {
  if (m_turnA == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(turnA);
  m_turnA = value;
  if (!signalsDisabled()) {
    emit_signal(turnAModified(), this, value);
  }

  setModified();
}

int Troop::Conditions::turnB() const {
  return m_turnB;
}

void Troop::Conditions::setTurnB(const int value) {
  if (m_turnB == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(turnB);
  m_turnB = value;
  if (!signalsDisabled()) {
    emit_signal(turnBModified(), this, value);
  }

  setModified();
}

bool Troop::Conditions::turnEnding() const {
  return m_turnEnding;
}

void Troop::Conditions::setTurnEnding(const bool value) {
  if (m_turnEnding == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(turnEnding);
  m_turnEnding = value;
  if (!signalsDisabled()) {
    emit_signal(turnEndingModified(), this, value);
  }

  setModified();
}

bool Troop::Conditions::turnValid() const {
  return m_turnValid;
}

void Troop::Conditions::setTurnValid(const bool value) {
  if (m_turnValid == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(turnValid);
  m_turnValid = value;
  if (!signalsDisabled()) {
    emit_signal(turnValidModified(), this, value);
  }

  setModified();
}

void Troop::Conditions::acceptValues() {
  MODIFIABLE_ACCEPT_VALUE(actorHp);
  MODIFIABLE_ACCEPT_VALUE(actorId);
  MODIFIABLE_ACCEPT_VALUE(actorValid);
  MODIFIABLE_ACCEPT_VALUE(enemyIndex);
  MODIFIABLE_ACCEPT_VALUE(enemyHp);
  MODIFIABLE_ACCEPT_VALUE(enemyValid);
  MODIFIABLE_ACCEPT_VALUE(switchId);
  MODIFIABLE_ACCEPT_VALUE(switchValid);
  MODIFIABLE_ACCEPT_VALUE(turnA);
  MODIFIABLE_ACCEPT_VALUE(turnB);
  MODIFIABLE_ACCEPT_VALUE(turnEnding);
  MODIFIABLE_ACCEPT_VALUE(turnValid);
}

void Troop::Conditions::restoreValues() {
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(actorHp);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(actorId);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(actorValid);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(enemyIndex);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(enemyHp);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(enemyValid);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(switchId);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(switchValid);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(turnA);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(turnB);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(turnEnding);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(turnValid);
}

rpgmutils::signal<void(Troop::Conditions*, int)>& Troop::Conditions::actorHpModified() {
  if (!m_actorHpModified) {
    m_actorHpModified.emplace();
  }

  return *m_actorHpModified;
}

rpgmutils::signal<void(Troop::Conditions*, int)>& Troop::Conditions::actorIdModified() {
  if (!m_actorIdModified) {
    m_actorIdModified.emplace();
  }

  return *m_actorIdModified;
}

rpgmutils::signal<void(Troop::Conditions*, bool)>& Troop::Conditions::actorValidModified() {
  if (!m_actorValidModified) {
    m_actorValidModified.emplace();
  }

  return *m_actorValidModified;
}

rpgmutils::signal<void(Troop::Conditions*, int)>& Troop::Conditions::enemyIndexModified() {
  if (!m_enemyIndexModified) {
    m_enemyIndexModified.emplace();
  }

  return *m_enemyIndexModified;
}

rpgmutils::signal<void(Troop::Conditions*, int)>& Troop::Conditions::enemyHpModified() {
  if (!m_enemyHpModified) {
    m_enemyHpModified.emplace();
  }

  return *m_enemyHpModified;
}

rpgmutils::signal<void(Troop::Conditions*, bool)>& Troop::Conditions::enemyValidModified() {
  if (!m_enemyValidModified) {
    m_enemyValidModified.emplace();
  }

  return *m_enemyValidModified;
}

rpgmutils::signal<void(Troop::Conditions*, int)>& Troop::Conditions::switchIdModified() {
  if (!m_switchIdModified) {
    m_switchIdModified.emplace();
  }

  return *m_switchIdModified;
}

rpgmutils::signal<void(Troop::Conditions*, bool)>& Troop::Conditions::switchValidModified() {
  if (!m_switchValidModified) {
    m_switchValidModified.emplace();
  }

  return *m_switchValidModified;
}

rpgmutils::signal<void(Troop::Conditions*, int)>& Troop::Conditions::turnAModified() {
  if (!m_turnAModified) {
    m_turnAModified.emplace();
  }

  return *m_turnAModified;
}

rpgmutils::signal<void(Troop::Conditions*, int)>& Troop::Conditions::turnBModified() {
  if (!m_turnBModified) {
    m_turnBModified.emplace();
  }

  return *m_turnBModified;
}

rpgmutils::signal<void(Troop::Conditions*, bool)>& Troop::Conditions::turnEndingModified() {
  if (!m_turnEndingModified) {
    m_turnEndingModified.emplace();
  }

  return *m_turnEndingModified;
}

rpgmutils::signal<void(Troop::Conditions*, bool)>& Troop::Conditions::turnValidModified() {
  if (!m_turnValidModified) {
    m_turnValidModified.emplace();
  }

  return *m_turnValidModified;
}

Troop::Conditions& Troop::Page::conditions() {
  return m_conditions;
}

const Troop::Conditions& Troop::Page::conditions() const {
  return m_conditions;
}

void Troop::Page::setConditions(const Conditions& value) {
  if (m_conditions == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(conditions);
  m_conditions = value;
  if (!signalsDisabled()) {
    emit_signal(conditionsModified(), this, value);
  }

  setModified();
}

TrackedVector<std::shared_ptr<IEventCommand>>& Troop::Page::list() {
  return m_list;
}

const TrackedVector<std::shared_ptr<IEventCommand>>& Troop::Page::list() const {
  return m_list;
}

void Troop::Page::setList(const TrackedVector<std::shared_ptr<IEventCommand>>& value) {
  if (m_list == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(list);
  m_list = value;
  if (!signalsDisabled()) {
    emit_signal(listModified(), this, value);
  }

  setModified();
}

int Troop::Page::span() const {
  return m_span;
}

void Troop::Page::setSpan(int value) {
  if (m_span == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(span);
  m_span = value;
  if (!signalsDisabled()) {
    emit_signal(spanModified(), this, value);
  }

  setModified();
}

void Troop::Page::forEachChild(const std::function<void(IModifiable&)>& visit) {
  visitChildren(visit, m_conditions, m_list);
}

void Troop::Page::acceptValues() {
  MODIFIABLE_ACCEPT_VALUE(conditions);
  MODIFIABLE_ACCEPT_VALUE(list);
  MODIFIABLE_ACCEPT_VALUE(span);
}

void Troop::Page::restoreValues() {
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(conditions);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(list);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(span);
}

bool Troop::Page::hasUntrackedChanges() const {
  return m_list.is_dirty();
}

void Troop::Page::clearUntrackedChanges(const std::uint64_t savedAt) {
  m_list.clear_dirty(savedAt);
}

rpgmutils::signal<void(Troop::Page*, const Troop::Conditions&)>& Troop::Page::conditionsModified() {
  if (!m_conditionsModified) {
    m_conditionsModified.emplace();
  }

  return *m_conditionsModified;
}

rpgmutils::signal<void(Troop::Page*, const TrackedVector<std::shared_ptr<IEventCommand>>&)>& Troop::Page::listModified() {
  if (!m_listModified) {
    m_listModified.emplace();
  }

  return *m_listModified;
}

rpgmutils::signal<void(Troop::Page*, int)>& Troop::Page::spanModified() {
  if (!m_spanModified) {
    m_spanModified.emplace();
  }

  return *m_spanModified;
}

Troop::Member* Troop::member(const int index) {
  if (index < 0 || !std::cmp_less(index, m_members.size())) {
    return nullptr;
  }

  return &m_members.at(static_cast<std::size_t>(index));
}

const Troop::Member* Troop::member(const int index) const {
  if (index < 0 || !std::cmp_less(index, m_members.size())) {
    return nullptr;
  }

  return &m_members.at(static_cast<std::size_t>(index));
}

void Troop::setValid(bool valid) {
  if (m_isValid == valid) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(isValid);
  m_isValid = valid;
  setModified();
}

int Troop::id() const {
  return m_id;
}

void Troop::setId(const int id) {
  if (m_id == id) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(id);
  m_id = id;
  if (!signalsDisabled()) {
    emit_signal(idModified(), this, id);
  }

  setModified();
}

std::vector<Troop::Member>& Troop::members() {
  return m_members;
}

const std::vector<Troop::Member>& Troop::members() const {
  return m_members;
}

void Troop::setMembers(const std::vector<Member>& value) {
  if (m_members == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(members);
  m_members = value;
  if (!signalsDisabled()) {
    emit_signal(membersModified(), this, value);
  }

  setModified();
}

const std::string& Troop::name() const {
  return m_name;
}

void Troop::setName(const std::string& name) {
  if (m_name == name) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(name);
  m_name = name;
  if (!signalsDisabled()) {
    emit_signal(nameModified(), this, name);
  }

  setModified();
}

std::vector<Troop::Page>& Troop::pages() {
  return m_pages;
}

const std::vector<Troop::Page>& Troop::pages() const {
  return m_pages;
}

void Troop::setPages(const std::vector<Page>& value) {
  if (m_pages == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(pages);
  m_pages = value;
  if (!signalsDisabled()) {
    emit_signal(pagesModified(), this, value);
  }

  setModified();
}

void Troop::forEachChild(const std::function<void(IModifiable&)>& visit) {
  visitChildren(visit, m_members, m_pages);
}

void Troop::acceptValues() {
  MODIFIABLE_ACCEPT_VALUE(isValid);
  MODIFIABLE_ACCEPT_VALUE(id);
  MODIFIABLE_ACCEPT_VALUE(members);
  MODIFIABLE_ACCEPT_VALUE(name);
  MODIFIABLE_ACCEPT_VALUE(pages);
}

void Troop::restoreValues() {
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(isValid);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(id);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(members);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(name);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(pages);
}

rpgmutils::signal<void(Troop*, int)>& Troop::idModified() {
  if (!m_idModified) {
    m_idModified.emplace();
  }

  return *m_idModified;
}

rpgmutils::signal<void(Troop*, const std::vector<Troop::Member>&)>& Troop::membersModified() {
  if (!m_membersModified) {
    m_membersModified.emplace();
  }

  return *m_membersModified;
}

rpgmutils::signal<void(Troop*, const std::string&)>& Troop::nameModified() {
  if (!m_nameModified) {
    m_nameModified.emplace();
  }

  return *m_nameModified;
}

rpgmutils::signal<void(Troop*, const std::vector<Troop::Page>&)>& Troop::pagesModified() {
  if (!m_pagesModified) {
    m_pagesModified.emplace();
  }

  return *m_pagesModified;
}

void to_json(nlohmann::ordered_json& data, const Troop::Conditions& condition) {
  data = {
      {"actorHp", condition.m_actorHp},       {"actorId", condition.m_actorId},       {"actorValid", condition.m_actorValid}, {"enemyHp", condition.m_enemyHp},
      {"enemyIndex", condition.m_enemyIndex}, {"enemyValid", condition.m_enemyValid}, {"switchId", condition.m_switchId},     {"switchValid", condition.m_switchValid},
      {"turnA", condition.m_turnA},           {"turnB", condition.m_turnB},           {"turnEnding", condition.m_turnEnding}, {"turnValid", condition.m_turnValid},
  };
}

void from_json(const nlohmann::ordered_json& data, Troop::Conditions& condition) {
  const Troop::Conditions defaults;
  condition.m_actorHp = data.value("actorHp", defaults.m_actorHp);
  condition.m_actorId = data.value("actorId", defaults.m_actorId);
  condition.m_actorValid = data.value("actorValid", defaults.m_actorValid);
  condition.m_enemyHp = data.value("enemyHp", defaults.m_enemyHp);
  condition.m_enemyIndex = data.value("enemyIndex", defaults.m_enemyIndex);
  condition.m_enemyValid = data.value("enemyValid", defaults.m_enemyValid);
  condition.m_switchId = data.value("switchId", defaults.m_switchId);
  condition.m_switchValid = data.value("switchValid", defaults.m_switchValid);
  condition.m_turnA = data.value("turnA", defaults.m_turnA);
  condition.m_turnB = data.value("turnB", defaults.m_turnB);
  condition.m_turnEnding = data.value("turnEnding", defaults.m_turnEnding);
  condition.m_turnValid = data.value("turnValid", defaults.m_turnValid);
  condition.markSaved();
}

void to_json(nlohmann::ordered_json& data, const Troop::Page& page) {
  auto list = nlohmann::ordered_json::array();
  CommandParser::serialize(list, page.m_list);
  data = {{"conditions", page.m_conditions}, {"list", std::move(list)}, {"span", page.m_span}};
}

void from_json(const nlohmann::ordered_json& data, Troop::Page& page) {
  const EditStamp::Loading loading;
  page.m_conditions = data.value("conditions", Troop::Conditions{});
  const auto list = data.find("list");
  if (list != data.end() && list->is_array()) {
    CommandParser parser;
    page.m_list = parser.parse(*list);
  } else {
    page.m_list = {};
  }

  page.m_span = data.value("span", 0);
  page.markSaved();
}

void to_json(nlohmann::ordered_json& data, const Troop::Member& member) {
  data = {
      {"enemyId", member.m_enemyId},
      {"x", member.m_x},
      {"y", member.m_y},
      {"hidden", member.m_hidden},
  };
}

void from_json(const nlohmann::ordered_json& data, Troop::Member& member) {
  const Troop::Member defaults;
  member.m_enemyId = data.value("enemyId", defaults.m_enemyId);
  member.m_x = data.value("x", defaults.m_x);
  member.m_y = data.value("y", defaults.m_y);
  member.m_hidden = data.value("hidden", defaults.m_hidden);
  member.markSaved();
}

void to_json(nlohmann::ordered_json& data, const Troop& troop) {
  data = {
      {"id", troop.m_id},
      {"members", troop.m_members},
      {"name", troop.m_name},
      {"pages", troop.m_pages},
  };
}

void from_json(const nlohmann::ordered_json& data, Troop& troop) {
  const EditStamp::Loading loading;
  troop.m_isValid = data.is_object();
  if (troop.m_isValid) {
    troop.m_id = data.value("id", 0);
    troop.m_members = data.value("members", std::vector<Troop::Member>{});
    troop.m_name = data.value("name", std::string{});
    troop.m_pages = data.value("pages", std::vector<Troop::Page>{});
  } else {
    troop.m_id = 0;
    troop.m_members.clear();
    troop.m_name.clear();
    troop.m_pages.clear();
  }

  troop.markSaved();
}
