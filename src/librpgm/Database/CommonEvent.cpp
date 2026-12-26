#include "Database/CommonEvent.hpp"
#include "Database/EventCommands/CommandReference.hpp"

[[nodiscard]] int CommonEvent::id() const {
  return m_id;
}

void CommonEvent::setId(const int id) {
  m_id = id;
}

TrackedVector<std::shared_ptr<IEventCommand>>& CommonEvent::commands() {
  return m_commands;
}

const TrackedVector<std::shared_ptr<IEventCommand>>& CommonEvent::commands() const {
  return m_commands;
}

void CommonEvent::setCommands(const TrackedVector<std::shared_ptr<IEventCommand>>& commands) {
  if (m_commands == commands) {
    return;
  }
  MODIFIABLE_SET_OLD_VALUE(commands);
  m_commands = commands;
  if (!signalsDisabled()) {
    emit_signal(commandsModified(), this, commands);
  }
  setModified();
}

const std::string& CommonEvent::name() const {
  return m_name;
}

void CommonEvent::setName(const std::string& name) {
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

int CommonEvent::switchId() const {
  return m_switchId;
}

void CommonEvent::setSwitchId(const int id) {
  if (m_switchId == id) {
    return;
  }
  MODIFIABLE_SET_OLD_VALUE(switchId);
  m_switchId = id;
  if (!signalsDisabled()) {
    emit_signal(switchIdModified(), this, id);
  }
  setModified();
}

CommonEventTriggerType CommonEvent::trigger() const {
  return m_trigger;
}

void CommonEvent::setTrigger(const CommonEventTriggerType trigger) {
  if (m_trigger == trigger) {
    return;
  }
  MODIFIABLE_SET_OLD_VALUE(trigger);
  m_trigger = trigger;
  if (!signalsDisabled()) {
    emit_signal(triggerModified(), this, trigger);
  }
  setModified();
}

void CommonEvent::forEachChild(const std::function<void(IModifiable&)>& visit) {
  visitChildren(visit, m_commands);
}

void CommonEvent::acceptValues() {
  MODIFIABLE_ACCEPT_VALUE(id);
  MODIFIABLE_ACCEPT_VALUE(commands);
  MODIFIABLE_ACCEPT_VALUE(name);
  MODIFIABLE_ACCEPT_VALUE(switchId);
  MODIFIABLE_ACCEPT_VALUE(trigger);
}

void CommonEvent::restoreValues() {
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(id);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(commands);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(name);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(switchId);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(trigger);
}

bool CommonEvent::hasUntrackedChanges() const {
  return m_commands.is_dirty();
}

void CommonEvent::clearUntrackedChanges(const std::uint64_t savedAt) {
  m_commands.clear_dirty(savedAt);
}

rpgmutils::signal<void(CommonEvent*, int)>& CommonEvent::idModified() {
  if (!m_idModified) {
    m_idModified.emplace();
  }
  return *m_idModified;
}

rpgmutils::signal<void(CommonEvent*, const TrackedVector<std::shared_ptr<IEventCommand>>&)>& CommonEvent::commandsModified() {
  if (!m_commandsModified) {
    m_commandsModified.emplace();
  }
  return *m_commandsModified;
}

rpgmutils::signal<void(CommonEvent*, const std::string&)>& CommonEvent::nameModified() {
  if (!m_nameModified) {
    m_nameModified.emplace();
  }
  return *m_nameModified;
}

rpgmutils::signal<void(CommonEvent*, int)>& CommonEvent::switchIdModified() {
  if (!m_switchIdModified) {
    m_switchIdModified.emplace();
  }
  return *m_switchIdModified;
}

rpgmutils::signal<void(CommonEvent*, CommonEventTriggerType)>& CommonEvent::triggerModified() {
  if (!m_triggerModified) {
    m_triggerModified.emplace();
  }
  return *m_triggerModified;
}

void to_json(nlohmann::ordered_json& to, const CommonEvent& event) {
  CommandParser parser;
  nlohmann::ordered_json commands;
  parser.serialize(commands, event.commands());

  to = nlohmann::ordered_json{
      {"id", event.m_id}, {"list", commands}, {"name", event.m_name}, {"switchId", event.m_switchId}, {"trigger", event.m_trigger},
  };
}

void from_json(const nlohmann::ordered_json& from, CommonEvent& event) {
  event.m_id = from.value("id", event.m_id);
  event.m_name = from.value("name", event.m_name);
  CommandParser parser;
  event.m_commands = parser.parse(from.at("list"));
  event.m_switchId = from.value("switchId", event.m_switchId);
  event.m_trigger = from.value("trigger", event.m_trigger);
}

bool CommonEvent::hasStringReference(const std::string& text, SearchType type) {
  return type == SearchType::EventName && name().contains(text);
}

bool CommonEvent::setStringReference(const std::string& text, const std::string& replacement, SearchType type) {
  auto value = name();
  CommandReference ref(type, text, &replacement);
  ref.text(value, SearchType::EventName);
  if (ref.matched()) {
    setName(value);
  }
  return ref.matched();
}

bool CommonEvent::hasReference(int targetId, SearchType type) {
  return targetId != 0 && type == SearchType::Switch && trigger() != CommonEventTriggerType::None && switchId() == targetId;
}

bool CommonEvent::setReference(int targetId, int newId, SearchType type) {
  if (targetId == newId || !hasReference(targetId, type)) {
    return false;
  }
  setSwitchId(newId);
  return true;
}
