#include "Editor/Database/TroopController.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/TroopFormation.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/RecordSelection.hpp"
#include "Editor/Database/TroopLayout.hpp"
#include "glacier/util/Math.hpp"
#include <algorithm>
#include <charconv>
#include <cstddef>
#include <optional>
#include <string>
#include <system_error>
#include <utility>

namespace editor::record {
const TroopController::Enemy* TroopController::enemyAt(int row) const {
  return row >= 0 && std::cmp_less(row, m_enemies.size()) ? &m_enemies.at(row) : nullptr;
}

const TroopController::Enemy* TroopController::enemy(int slot) const {
  const auto found = std::ranges::lower_bound(m_enemies, slot, {}, &Enemy::slot);
  return found != m_enemies.end() && found->slot == slot ? &*found : nullptr;
}

std::optional<int> TroopController::battleTestSlot() const {
  if (!current() || !m_path.starts_with('/')) {
    return std::nullopt;
  }

  // Both engines index Troops.json by testTroopId, even when the record has no id.
  int slot{};
  const auto* end = m_path.data() + m_path.size();
  const auto parsed = std::from_chars(m_path.data() + 1, end, slot);
  if (parsed.ec != std::errc{} || parsed.ptr != end || slot < 1) {
    return std::nullopt;
  }

  return slot;
}

bool TroopController::removeMember(int index) const {
  if (!current() || m_members != field(m_selected->value(), "members")) {
    return false;
  }

  using Formation = ProjectFiles::TroopFormation;
  auto& pages = m_selected->pages;
  rpgm::DatabaseDocuments::Input input;
  std::optional<Formation::Skills> skills;
  const auto lookup = [&] {
    if (!skills) {
      const auto* records = pages.editedCatalogue("skills");
      if (!records) {
        input = rpgm::databaseInput(rpgm::files::dataFile(pages.file().parent_path(), rpgm::files::SKILLS));
        if (input) {
          records = &input->value();
        }
      }

      skills = Formation::Skills{.records = records, .mz = m_mz};
    }

    return *skills;
  };

  auto troop = m_selected->value();
  return Formation::removeMember(troop, index, lookup) && pages.set(m_path, std::move(troop));
}

void TroopController::setPreview(Battleback images) {
  if (!current()) {
    return;
  }

  // Choosing the System pair again resumes following edits and undo.
  if (images == m_settings.background) {
    m_preview.reset();
  } else {
    m_preview = std::move(images);
  }
}

int TroopController::loadCatalog(int row) {
  const auto* previous = enemyAt(row);
  const int selected = previous == nullptr ? 0 : previous->slot;
  const auto& pages = m_selected->pages;
  const auto directory = pages.file().parent_path();
  const auto* enemies = pages.editedCatalogue("enemies");
  const auto input = enemies == nullptr ? rpgm::databaseInput(rpgm::files::dataFile(directory, rpgm::files::ENEMIES)) : nullptr;
  if (input) {
    enemies = &input->value();
  }

  m_enemies.clear();
  int next = 0;
  if (enemies != nullptr && enemies->is_array()) {
    // MV and MZ use the Enemies.json slot even when a record has a different embedded ID.
    for (std::size_t index = 1; index < enemies->size() && std::in_range<int>(index); ++index) {
      const auto& entry = enemies->at(index);
      if (!entry.is_object()) {
        continue;
      }

      const int slot = static_cast<int>(index);
      if (slot == selected) {
        next = static_cast<int>(m_enemies.size());
      }

      m_enemies.push_back({.slot = slot, .name = text(entry, "name"), .image = text(entry, "battlerName"), .hue = integer(entry, "battlerHue")});
    }
  }

  m_settings = {};
  const auto* system = pages.editedCatalogue("elements");
  const auto settings = system == nullptr ? rpgm::databaseInput(rpgm::files::dataFile(directory, rpgm::files::SYSTEM)) : nullptr;
  if (settings) {
    system = &settings->value();
  }

  m_mz = system != nullptr && (system->contains("advanced") || system->contains("battleSystem"));
  if (system != nullptr) {
    const auto& switches = field(*system, "switches");
    if (switches.is_array()) {
      for (std::size_t index = 1; index < switches.size() && std::in_range<int>(index); ++index) {
        const auto& label = switches.at(index);
        if (label.is_string()) {
          m_settings.switches.emplace(static_cast<int>(index), label.get<std::string>());
        }
      }
    }

    const auto& advanced = field(*system, "advanced");
    m_settings.sideView = flag(*system, "optSideView");
    m_settings.width = glacier::util::clamp(integer(advanced, "screenWidth", TroopLayout::SCREEN_WIDTH), 1, 16384);
    m_settings.height = glacier::util::clamp(integer(advanced, "screenHeight", TroopLayout::SCREEN_HEIGHT), 1, 16384);
    m_settings.background.back = text(*system, "battleback1Name");
    m_settings.background.front = text(*system, "battleback2Name");
  }

  return m_enemies.empty() ? -1 : next;
}
} // namespace editor::record
