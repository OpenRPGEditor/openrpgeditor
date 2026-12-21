
#include "Database/Tileset.hpp"
#include "Database/Globals.hpp"

[[nodiscard]] int Tileset::id() const {
  return m_id;
}

void Tileset::setId(const int id) {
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

[[nodiscard]] const std::vector<std::optional<int>>& Tileset::flags() const {
  return m_flags;
}

int Tileset::flag(int idx) const {
  if (idx < 0 || idx >= TileHelper::TILE_ID_MAX || static_cast<std::size_t>(idx) >= m_flags.size()) {
    return 0;
  }

  return m_flags[idx].value_or(0);
}

void Tileset::setFlags(const std::vector<std::optional<int>>& flags) {
  if (m_flags == flags) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(flags);
  m_flags = flags;
  if (!signalsDisabled()) {
    emit_signal(flagsModified(), this, flags);
  }

  setModified();
}

void Tileset::replaceFlag(int idx, int value) {
  if (idx < 0 || idx >= TileHelper::TILE_ID_MAX || flag(idx) == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(flags);
  if (static_cast<std::size_t>(idx) >= m_flags.size()) {
    m_flags.resize(idx + 1);
  }

  m_flags[idx] = value;
  if (!signalsDisabled()) {
    emit_signal(flagsModified(), this, m_flags);
  }

  setModified();
}

void Tileset::setFlag(int idx, int mask, bool enabled) {
  const int current = flag(idx);
  replaceFlag(idx, enabled ? current | mask : current & ~mask);
}

void Tileset::setTerrainTag(int idx, int tag) {
  const auto terrain = static_cast<unsigned>(tag) << 12;
  replaceFlag(idx, static_cast<int>(terrain | (flag(idx) & 0xFFF)));
}

[[nodiscard]] Tileset::Mode Tileset::mode() const {
  return m_mode;
}

void Tileset::setMode(const Mode mode) {
  if (m_mode == mode) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(mode);
  m_mode = mode;
  if (!signalsDisabled()) {
    emit_signal(modeModified(), this, mode);
  }

  setModified();
}

[[nodiscard]] const std::string& Tileset::name() const {
  return m_name;
}

void Tileset::setName(const std::string& name) {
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

[[nodiscard]] const std::string& Tileset::note() const {
  return m_note;
}

void Tileset::setNote(const std::string& note) {
  if (m_note == note) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(note);
  m_note = note;
  if (!signalsDisabled()) {
    emit_signal(noteModified(), this, note);
  }

  setModified();
}

[[nodiscard]] const std::array<std::string, 9>& Tileset::tilesetNames() const {
  return m_tilesetNames;
}

void Tileset::setTilesetNames(const std::array<std::string, 9>& tilesetNames) {
  if (m_tilesetNames == tilesetNames) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(tilesetNames);
  m_tilesetNames = tilesetNames;
  if (!signalsDisabled()) {
    emit_signal(tilesetNamesModified(), this, tilesetNames);
  }

  setModified();
}

[[nodiscard]] const std::string& Tileset::tilesetName(const int idx) const {
  assert(idx >= 0 && idx < m_tilesetNames.size());
  return m_tilesetNames[idx];
}

void Tileset::setTilesetName(const int idx, const std::string& name) {
  assert(idx >= 0 && idx < m_tilesetNames.size());
  if (m_tilesetNames[idx] == name) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(tilesetNames);
  m_tilesetNames[idx] = name;
  if (!signalsDisabled()) {
    emit_signal(tilesetNamesModified(), this, m_tilesetNames);
  }

  setModified();
}

void Tileset::acceptValues() {
  MODIFIABLE_ACCEPT_VALUE(id);
  MODIFIABLE_ACCEPT_VALUE(flags);
  MODIFIABLE_ACCEPT_VALUE(mode);
  MODIFIABLE_ACCEPT_VALUE(name);
  MODIFIABLE_ACCEPT_VALUE(note);
  MODIFIABLE_ACCEPT_VALUE(tilesetNames);
}

void Tileset::restoreValues() {
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(id);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(flags);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(mode);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(name);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(note);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(tilesetNames);
}

rpgmutils::signal<void(Tileset*, int)>& Tileset::idModified() {
  if (!m_idModified) {
    m_idModified.emplace();
  }

  return *m_idModified;
}

rpgmutils::signal<void(Tileset*, const std::vector<std::optional<int>>&)>& Tileset::flagsModified() {
  if (!m_flagsModified) {
    m_flagsModified.emplace();
  }

  return *m_flagsModified;
}

rpgmutils::signal<void(Tileset*, Tileset::Mode)>& Tileset::modeModified() {
  if (!m_modeModified) {
    m_modeModified.emplace();
  }

  return *m_modeModified;
}

rpgmutils::signal<void(Tileset*, const std::string&)>& Tileset::nameModified() {
  if (!m_nameModified) {
    m_nameModified.emplace();
  }

  return *m_nameModified;
}

rpgmutils::signal<void(Tileset*, const std::string&)>& Tileset::noteModified() {
  if (!m_noteModified) {
    m_noteModified.emplace();
  }

  return *m_noteModified;
}

rpgmutils::signal<void(Tileset*, const std::array<std::string, 9>&)>& Tileset::tilesetNamesModified() {
  if (!m_tilesetNamesModified) {
    m_tilesetNamesModified.emplace();
  }

  return *m_tilesetNamesModified;
}

void to_json(nlohmann::ordered_json& j, const Tileset& tileset) {
  j = {
      {"id", tileset.m_id}, {"flags", tileset.m_flags}, {"mode", tileset.m_mode}, {"name", tileset.m_name}, {"note", tileset.m_note}, {"tilesetNames", tileset.m_tilesetNames},
  };
}

void from_json(const nlohmann::ordered_json& j, Tileset& tileset) {
  tileset.m_id = j.value("id", tileset.m_id);
  tileset.m_flags = j.value("flags", tileset.m_flags);
  tileset.m_mode = j.value("mode", tileset.m_mode);
  tileset.m_name = j.value("name", tileset.m_name);
  tileset.m_note = j.value("note", tileset.m_note);
  tileset.m_tilesetNames = j.value("tilesetNames", tileset.m_tilesetNames);
}
