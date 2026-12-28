#ifndef ORE_EDITOR_DATABASE_ACTOR_CONTROLLER_HPP
#define ORE_EDITOR_DATABASE_ACTOR_CONTROLLER_HPP

#include "Database/ActorDocument.hpp"
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Editor/Database/ActorEquipment.hpp"
#include "Editor/Database/RecordSelection.hpp"
#include "Editor/Project/ObjectLimitsPriv.hpp"
#include <algorithm>
#include <cctype>
#include <cstddef>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace editor {
class ActorController {
public:
  using Document = ProjectFiles::ActorDocument;
  using Json = nlohmann::ordered_json;
  using CatalogueProvider = std::function<const Json*(std::string_view)>;

  [[nodiscard]] Document& document() {
    return m_document;
  }

  [[nodiscard]] const Document& document() const {
    return m_document;
  }

  [[nodiscard]] const std::filesystem::path& directory() const {
    return m_directory;
  }

  void setCatalogueProvider(CatalogueProvider provider) {
    m_provider = std::move(provider);
  }

  [[nodiscard]] const Json& classes() const {
    return catalogue("classes", rpgm::files::CLASSES, m_classes);
  }

  [[nodiscard]] const Json& equipment(bool weapon) const {
    return weapon ? catalogue("weapons", rpgm::files::WEAPONS, m_weapons) : catalogue("armors", rpgm::files::ARMORS, m_armors);
  }

  bool load(const std::filesystem::path& file, bool reload) {
    if (!m_document.load(file, reload)) {
      // A failed reload must leave the current draft and selection intact.
      if (!reload) {
        m_document = {};
        reset({});
      }

      return false;
    }

    reset(file.parent_path());
    return true;
  }

  bool filter(std::string_view query, bool nameOnly) {
    if (query == m_query && nameOnly == m_nameOnly) {
      return false;
    }

    m_query = query;
    m_nameOnly = nameOnly;
    rebuild(row() >= 0 ? row() : m_previous);
    return true;
  }

  [[nodiscard]] int count() const {
    return static_cast<int>(m_rows.size());
  }

  [[nodiscard]] int selection() const {
    return m_selection;
  }

  bool select(int index) {
    if (index < 0 || index >= count()) {
      return false;
    }

    if (index != m_selection) {
      cancelImage();
      cancelEquipment();
    }

    m_selection = index;
    return true;
  }

  // A list position, compact document row and RPG Maker ID can all differ.
  [[nodiscard]] int row() const {
    return m_selection < 0 ? -1 : m_rows.at(static_cast<std::size_t>(m_selection));
  }

  [[nodiscard]] std::string label(int index) const {
    const auto slot = static_cast<std::size_t>(m_rows.at(static_cast<std::size_t>(index)));
    const auto& actor = m_document.records().at(slot);
    return std::format("{:04}: {}{}", actor.index, actor.name, m_document.isRecordModified(slot) ? "*" : "");
  }

  [[nodiscard]] int indexOf(int id) const {
    for (int index = 0; index < count(); ++index) {
      const auto slot = m_rows.at(static_cast<std::size_t>(index));
      if (std::cmp_equal(m_document.records().at(static_cast<std::size_t>(slot)).index, id)) {
        return index;
      }
    }

    return -1;
  }

  [[nodiscard]] bool hasTraitReference(int id, int trait) const {
    if (id <= 0 || trait < 0) {
      return false;
    }

    const auto& records = m_document.records();
    const auto found = std::ranges::lower_bound(records, static_cast<std::size_t>(id), {}, &Document::Record::index);
    return found != records.end() && std::cmp_equal(found->index, id) && found->traits().is_array() && std::cmp_less(trait, found->traits().size());
  }

  [[nodiscard]] const Document::Record& current() const {
    return m_document.records().at(static_cast<std::size_t>(row()));
  }

  [[nodiscard]] Json copy() const {
    return m_document.copy(static_cast<std::size_t>(row()));
  }

  bool setImage(Document::Graphic graphic, std::string name, int index) {
    return row() >= 0 && m_document.setImage(static_cast<std::size_t>(row()), graphic, std::move(name), index);
  }

  struct ImageRequest {
    std::size_t actor{};
    Document::Graphic graphic{};
    std::string name;
    int index{};

    [[nodiscard]] Json character() const {
      return {{"characterName", name}, {"characterIndex", index}, {"direction", 2}, {"pattern", 1}};
    }
  };

  [[nodiscard]] std::optional<ImageRequest> beginImage(Document::Graphic graphic) {
    if (row() < 0) {
      return std::nullopt;
    }

    const auto& actor = current();
    m_image = ImageRequest{.actor = actor.index, .graphic = graphic, .name = actor.image(graphic), .index = actor.imageIndex(graphic)};
    return m_image;
  }

  void cancelImage() {
    m_image.reset();
  }

  bool acceptImage(std::string name, int faceIndex, const Json& character) {
    const auto request = std::exchange(m_image, std::nullopt);
    if (!request || row() < 0) {
      return false;
    }

    // Other fields can change while the picker is open. Compare only the requested image.
    const auto& actor = current();
    const auto graphic = request->graphic;
    if (actor.index != request->actor || actor.image(graphic) != request->name || actor.imageIndex(graphic) != request->index) {
      return false;
    }

    int index = 0;
    if (graphic == Document::Graphic::Face) {
      index = faceIndex;
    } else if (graphic == Document::Graphic::Character) {
      index = record::integer(character, "characterIndex");
    }

    return setImage(graphic, std::move(name), index);
  }

  struct EquipmentSlot {
    int type{};
    int id{};
    std::string name;
  };

  [[nodiscard]] std::vector<EquipmentSlot> equipmentSlots(int count) const {
    std::vector<EquipmentSlot> slots;
    if (row() < 0 || count <= 0) {
      return slots;
    }

    const auto& actor = current();
    const ActorEquipment rules(actor, classes());
    slots.reserve(static_cast<std::size_t>(count));
    for (int slot = 0; slot < count; ++slot) {
      const int type = rules.type(slot);
      const int id = actor.equipment(static_cast<std::size_t>(slot));
      std::string name;
      if (id > 0) {
        const auto& items = equipment(type == ActorEquipment::WEAPON);
        name = record::text(record::at(items, static_cast<std::size_t>(id)), "name");
      }

      slots.push_back({.type = type, .id = id, .name = std::move(name)});
    }

    return slots;
  }

  struct Choices {
    int selected{};
    std::map<int, std::string> items;
  };

  std::optional<Choices> beginEquipment(int slot, int count) {
    cancelEquipment();
    if (row() < 0 || slot < 0 || slot >= count) {
      return std::nullopt;
    }

    const auto& actor = current();
    const ActorEquipment rules(actor, classes());
    const int type = rules.type(slot);
    Choices choices;
    choices.selected = actor.equipment(static_cast<std::size_t>(slot));
    const auto& items = equipment(type == ActorEquipment::WEAPON);
    for (std::size_t id = 1; id < items.size(); ++id) {
      const auto& item = items.at(id);
      if (rules.allows(type, item)) {
        choices.items.emplace(static_cast<int>(id), record::text(item, "name"));
      }
    }

    m_pending = {.actor = actor.index, .slot = slot, .type = type, .id = choices.selected};
    return choices;
  }

  void cancelEquipment() {
    m_pending = {};
  }

  bool acceptEquipment(int id, int count) {
    const auto request = std::exchange(m_pending, EquipmentRequest{});
    if (row() < 0 || request.slot < 0 || request.slot >= count || id < 0) {
      return false;
    }

    const auto& actor = current();
    const auto slot = static_cast<std::size_t>(request.slot);
    if (actor.index != request.actor || actor.equipment(slot) != request.id || id == request.id) {
      return false;
    }

    const ActorEquipment rules(actor, classes());
    if (request.type != rules.type(request.slot)) {
      return false;
    }

    if (id > 0) {
      const auto& items = equipment(request.type == ActorEquipment::WEAPON);
      if (!rules.allows(request.type, record::at(items, static_cast<std::size_t>(id)))) {
        return false;
      }
    }

    return m_document.setEquipment(static_cast<std::size_t>(row()), slot, id, static_cast<std::size_t>(count));
  }

  [[nodiscard]] const Json& bindTraits() {
    const auto& actor = current();
    m_traitActor = actor.index;
    m_boundTraits = actor.traits();
    return m_boundTraits;
  }

  bool setTraits(Json traits) {
    // The list submits the entire array, even for a single edited trait.
    if (row() < 0 || current().index != m_traitActor || current().traits() != m_boundTraits) {
      return false;
    }

    if (!m_document.setTraits(static_cast<std::size_t>(row()), std::move(traits))) {
      return false;
    }

    m_boundTraits = current().traits();
    return true;
  }

  template <typename Field, typename Value>
  bool setField(Field Document::Record::* field, const Value& value) {
    if (row() < 0) {
      return false;
    }

    auto actor = current();
    actor.*field = value;
    return update(std::move(actor));
  }

  bool update(Document::Record actor) {
    return row() >= 0 && m_document.update(static_cast<std::size_t>(row()), std::move(actor));
  }

  bool paste(const Json& actors) {
    const int target = row();
    if (target < 0 || (!m_query.empty() && actors.size() != 1) || !m_document.paste(static_cast<std::size_t>(target), actors)) {
      return false;
    }

    rebuild(target);
    return true;
  }

  bool clear() {
    const int target = row();
    if (target < 0 || !m_document.clear(static_cast<std::size_t>(target))) {
      return false;
    }

    rebuild(target);
    return true;
  }

  bool setMaximum(int count) {
    const int target = row();
    if (count > m_document.maximum() && count > ObjectLimits(m_directory).records(rpgm::files::ACTORS)) {
      return false;
    }

    if (!m_document.setMaximum(count)) {
      return false;
    }

    rebuild(std::min(target, static_cast<int>(m_document.records().size()) - 1));
    return true;
  }

  bool undo(bool redo) {
    const int target = m_document.undo(redo);
    if (target < 0) {
      return false;
    }

    rebuild(target);
    return true;
  }

  bool save() {
    return !m_document.isModified() || m_document.save();
  }

  void discard() {
    const int target = row();
    m_document.discard();
    rebuild(target);
  }

private:
  using Input = rpgm::DatabaseDocuments::Input;

  [[nodiscard]] const Json& catalogue(std::string_view key, std::string_view file, Input& input) const {
    const auto* draft = m_provider ? m_provider(key) : nullptr;
    if (draft != nullptr && draft->is_array()) {
      return *draft;
    }

    if (!input && !m_directory.empty()) {
      input = rpgm::databaseInput(m_directory / file);
    }

    static const Json empty = Json::array();
    return input && input->value().is_array() ? input->value() : empty;
  }

  void reset(const std::filesystem::path& directory) {
    m_directory = directory;
    m_classes.reset();
    m_weapons.reset();
    m_armors.reset();
    rebuild(0);
  }

  [[nodiscard]] bool matches(std::string_view text) const {
    return !std::ranges::search(text, m_query, [](unsigned char left, unsigned char right) {
              return std::tolower(left) == std::tolower(right);
            }).empty();
  }

  void rebuild(int target) {
    cancelImage();
    cancelEquipment();
    m_previous = target;
    m_rows.clear();
    m_selection = -1;
    const auto& records = m_document.records();
    for (std::size_t slot = 0; slot < records.size(); ++slot) {
      const auto& actor = records.at(slot);
      if (!m_query.empty() && !(m_nameOnly ? matches(actor.name) : matches(std::format("{:04}: {}", actor.index, actor.name)))) {
        continue;
      }

      if (m_selection < 0 || std::cmp_equal(slot, target)) {
        m_selection = count();
      }

      m_rows.push_back(static_cast<int>(slot));
    }
  }

  struct EquipmentRequest {
    std::size_t actor{};
    int slot{-1};
    int type{};
    int id{};
  };

  std::optional<ImageRequest> m_image;
  EquipmentRequest m_pending;
  std::size_t m_traitActor{};
  Json m_boundTraits;
  Document m_document;
  CatalogueProvider m_provider;
  std::filesystem::path m_directory;
  mutable Input m_classes;
  mutable Input m_weapons;
  mutable Input m_armors;
  std::vector<int> m_rows;
  int m_selection{-1};
  int m_previous{-1};
  std::string m_query;
  bool m_nameOnly{};
};
} // namespace editor

#endif
