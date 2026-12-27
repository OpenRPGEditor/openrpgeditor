#ifndef ORE_TROOP_CONTROLLER_HPP
#define ORE_TROOP_CONTROLLER_HPP

#include "Database/TroopFormation.hpp"
#include "Database/TroopPages.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/RecordSelection.hpp"
#include "Editor/Database/TroopLayout.hpp"
#include <algorithm>
#include <filesystem>
#include <format>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace editor::record {
class TroopController {
public:
  struct Enemy {
    int slot{};
    std::string name;
    std::string image;
    int hue{};
  };

  struct Battleback {
    std::string back;
    std::string front;

    bool operator==(const Battleback&) const = default;
  };

  struct BattleSettings {
    DatabasePages::Names switches;
    bool sideView{};
    int width{TroopLayout::SCREEN_WIDTH};
    int height{TroopLayout::SCREEN_HEIGHT};
    Battleback background;
  };

  [[nodiscard]] const std::vector<Enemy>& enemies() const {
    return m_enemies;
  }

  [[nodiscard]] const BattleSettings& settings() const {
    return m_settings;
  }

  [[nodiscard]] const Battleback& preview() const {
    return m_preview ? *m_preview : m_settings.background;
  }

  void setPreview(Battleback images);

  [[nodiscard]] const Enemy* enemyAt(int row) const;
  [[nodiscard]] const Enemy* enemy(int slot) const;
  [[nodiscard]] int loadCatalog(int row);
  [[nodiscard]] std::optional<int> battleTestSlot() const;

  explicit TroopController(Selection& selected)
  : m_selected(&selected) {}

  void load() {
    const auto& troop = m_selected->value();
    if (m_file != m_selected->pages.file()) {
      m_preview.reset();
      m_copy = nullptr;
      m_page = 0;
    }

    if (m_path != m_selected->path) {
      m_page = 0;
    }

    m_document = m_selected->pages.watchRecord(m_selected->path).document;
    m_path = m_selected->path;
    m_file = m_selected->pages.file();
    m_id = integer(troop, "id");
    m_members = field(troop, "members");
    select(m_page);
  }

  void rename(std::string_view name) const {
    if (current()) {
      static_cast<void>(m_selected->set("name", std::string(name)));
    }
  }

  [[nodiscard]] bool commitMembers(const ProjectFiles::TroopFormation& formation) {
    if (!current() || m_members != field(m_selected->value(), "members") || (!m_members.is_array() && !m_members.is_null())) {
      return false;
    }

    auto rows = formation.records();
    if (!m_selected->set("members", rows)) {
      return false;
    }

    m_members = std::move(rows);
    return true;
  }

  [[nodiscard]] bool removeMember(int index) const;

  [[nodiscard]] int count() const {
    return pages().count();
  }

  [[nodiscard]] int index() const {
    return m_page;
  }

  void select(int index) {
    const int size = count();
    if (size == 0 || index < 0) {
      m_page = 0;
      return;
    }

    m_page = index >= size ? size - 1 : index;
  }

  [[nodiscard]] const Json& page() const {
    return pages().at(m_page);
  }

  [[nodiscard]] bool canPaste() const {
    return m_copy.is_object();
  }

  void copy() {
    m_copy = page();
  }

  [[nodiscard]] bool insert() {
    return insertAfter(rpgm::TroopPages::blank());
  }

  [[nodiscard]] bool paste() {
    return canPaste() && insertAfter(m_copy);
  }

  [[nodiscard]] bool move(int source, int target, int active) {
    return store(pages().moved(source, target), active);
  }

  [[nodiscard]] bool remove() {
    return store(pages().removed(m_page), m_page);
  }

  [[nodiscard]] bool clear() {
    return store(pages().cleared(m_page), m_page);
  }

  void setSpan(int span) const {
    if (current() && span >= 0 && page().is_object()) {
      static_cast<void>(m_selected->set(std::format("pages/{}/span", m_page), span));
    }
  }

  [[nodiscard]] Json conditions() const {
    return rpgm::TroopPages::conditions(field(page(), "conditions"));
  }

  [[nodiscard]] Json openConditions() {
    m_original = page();
    m_slot = m_page;
    return conditions();
  }

  void closeConditions() {
    m_original = nullptr;
    m_slot = -1;
  }

  [[nodiscard]] bool applyConditions(const Json& draft) const {
    if (!current() || m_slot != m_page || !m_original.is_object() || m_original != page()) {
      return false;
    }

    const auto& source = field(m_original, "conditions");
    const auto initial = rpgm::TroopPages::conditions(source);
    if (draft == initial) {
      return true;
    }

    if (!source.is_object() && !source.is_null()) {
      return false;
    }

    auto result = source.is_null() ? Json::object() : source;
    for (const auto& [key, value] : initial.items()) {
      if (draft.contains(key) && draft.at(key) != value) {
        result.update(Json{{key, draft.at(key)}});
      }
    }

    // An imported condition may be enabled but missing its target or threshold.
    // Materialize the complete group only when the user edits it.
    const auto complete = [&](const char* enabled, std::initializer_list<const char*> fields) {
      if (!flag(draft, enabled)) {
        return;
      }

      const bool unchanged = std::ranges::all_of(fields, [&](const char* key) {
        return draft.at(key) == initial.at(key);
      });
      if (flag(initial, enabled) && unchanged) {
        return;
      }

      for (const auto* key : fields) {
        result.update(Json{{key, draft.at(key)}});
      }
    };

    complete("turnValid", {"turnA", "turnB"});
    complete("actorValid", {"actorId", "actorHp"});
    complete("enemyValid", {"enemyIndex", "enemyHp"});
    complete("switchValid", {"switchId"});

    return m_selected->set(std::format("pages/{}/conditions", m_page), std::move(result));
  }

private:
  [[nodiscard]] bool current() const {
    const auto& troop = m_selected->value();
    if (!troop.is_object() || m_path != m_selected->path || m_id != integer(troop, "id")) {
      return false;
    }

    // Reload can replace the document without changing its path or contents.
    const auto document = m_document.lock();
    return document && document == m_selected->pages.watchRecord(m_path).document.lock();
  }

  [[nodiscard]] rpgm::TroopPages pages() const {
    return rpgm::TroopPages(m_selected->value());
  }

  bool store(std::optional<Json> list, int index) {
    if (!list || !current() || !m_selected->set("pages", std::move(*list))) {
      return false;
    }

    select(index);
    return true;
  }

  bool insertAfter(const Json& item) {
    const int index = count() == 0 ? 0 : m_page + 1;
    return store(pages().inserted(index, item), index);
  }

  Selection* m_selected;
  std::vector<Enemy> m_enemies;
  BattleSettings m_settings;
  std::optional<Battleback> m_preview;
  bool m_mz{};
  std::weak_ptr<const void> m_document;
  std::string m_path;
  std::filesystem::path m_file;
  int m_id{};
  int m_page{};
  int m_slot{-1};
  Json m_copy;
  Json m_original;
  Json m_members;
};
} // namespace editor::record

#endif
