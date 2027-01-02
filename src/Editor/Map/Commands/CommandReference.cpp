#include "Editor/Map/Commands/CommandReference.hpp"
#include "Database/Database.hpp"
#include "Database/Globals.hpp"
#include "Database/RecordNames.hpp"
#include "Database/System.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/Map/EventPageExtras.hpp"
#include "Editor/Picker/ObjectPicker.hpp"
#include "Editor/Project/ObjectLimitsPriv.hpp"
#include "glacier/core/Translation.hpp"
#include <algorithm>
#include <cstddef>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace editor {
namespace {
using Kind = CommandReference::Kind;

template <class Visitor>
void visit(CommandReference::Source source, const Visitor& visitor) {
  auto* db = Database::instance();
  if (!db) {
    return;
  }

  const auto offerRecord = [&](int id, std::string_view name) {
    return id > 0 && id <= ObjectLimits::UNLIMITED && visitor(id, name);
  };

  const auto indexed = [&](const rpgm::RecordNames& names) {
    for (const auto& [id, name] : names) {
      if (offerRecord(id, name)) {
        break;
      }
    }
  };

  const auto* catalogs = db->commandReferences();
  const auto records = [&](const auto& rows) {
    for (const auto& row : rows) {
      if (row.isValid() && offerRecord(row.id(), row.name())) {
        break;
      }
    }
  };

  switch (source.kind) {
  case Kind::EquipmentSlot:
    if (db->system) {
      const auto count = db->system->equipTypes().size();
      for (size_t index = 1; index < count && index <= ObjectLimits::UNLIMITED; ++index) {
        const int slot = static_cast<int>(index);
        if (visitor(slot, db->equipTypeName(db->slotIdToEquipId(source.actor, slot - 1)))) {
          break;
        }
      }
    }

    break;
  case Kind::EquipmentItem: {
    if (!db->system || source.slot <= 0 || std::cmp_greater_equal(source.slot, db->system->equipTypes().size()) || !db->actors || !db->actors->actor(source.actor) || !db->classes) {
      break;
    }

    const int type = db->slotIdToEquipId(source.actor, source.slot - 1);
    const bool weapon = type == 1;
    if (weapon ? !db->weapons : !db->armors) {
      break;
    }

    if (visitor(0, glacier::tr("None")) || db->isEquipTypeSealed(source.actor, type)) {
      break;
    }

    // Resolve actor and class permissions once for the whole picker.
    const auto allowed = db->traitsSet(source.actor, weapon ? TraitCode::Equip_Weapon : TraitCode::Equip_Armor);
    const auto offer = [&](const auto& item, int category) {
      return item.isValid() && item.id() > 0 && item.id() <= ObjectLimits::UNLIMITED && std::ranges::find(allowed, category) != allowed.end() && visitor(item.id(), item.name());
    };

    if (weapon) {
      for (const auto& item : db->weapons->weapons()) {
        if (offer(item, item.wtypeId())) {
          break;
        }
      }
    } else {
      for (const auto& item : db->armors->armors()) {
        if (item.etypeId() == type && offer(item, item.atypeId())) {
          break;
        }
      }
    }

    break;
  }
  case Kind::Switch:
  case Kind::Variable:
    if (db->system) {
      const auto& names = source.kind == Kind::Variable ? db->system->variables() : db->system->switches();
      for (size_t index = 1; index < names.size() && index <= ObjectLimits::UNLIMITED; ++index) {
        if (visitor(static_cast<int>(index), names.at(index))) {
          break;
        }
      }
    }

    break;
  case Kind::PartyTarget:
  case Kind::Actor:
    if (db->actors) {
      records(db->actors->actorList());
    }

    break;
  case Kind::Class:
    if (db->classes) {
      records(db->classes->classes());
    }

    break;
  case Kind::Skill:
    if (db->skills) {
      records(db->skills->skills());
    }

    break;
  case Kind::Item:
    if (db->items) {
      records(db->items->items());
    }

    break;
  case Kind::Weapon:
    if (db->weapons) {
      records(db->weapons->weapons());
    }

    break;
  case Kind::Armor:
    if (db->armors) {
      records(db->armors->armors());
    }

    break;
  case Kind::Troop:
    if (db->troops) {
      records(db->troops->troops());
    }

    break;
  case Kind::Tileset:
    if (db->tilesets) {
      records(db->tilesets->tilesets());
    } else if (catalogs != nullptr) {
      indexed(catalogs->tilesets);
    }

    break;
  case Kind::CommonEvent:
    if (db->commonEvents) {
      for (const auto& event : db->commonEvents->events()) {
        if (event && offerRecord(event->id(), event->name())) {
          break;
        }
      }
    } else if (catalogs != nullptr) {
      indexed(catalogs->commonEvents);
    }

    break;
  case Kind::Enemy:
    if (db->enemies) {
      records(db->enemies->enemies());
    }

    break;
  case Kind::Animation:
    if (db->animations) {
      records(db->animations->animations());
    } else if (catalogs != nullptr) {
      indexed(catalogs->animations);
    }

    break;
  case Kind::State:
    if (db->states) {
      records(db->states->states());
    }

    break;
  }
}

std::string title(Kind kind) {
  switch (kind) {
  case Kind::EquipmentSlot:
    return glacier::tr("Equipment Slot");
  case Kind::EquipmentItem:
    return glacier::tr("Equipment");
  case Kind::Switch:
    return glacier::tr("Switches");
  case Kind::Variable:
    return glacier::tr("Variables");
  case Kind::PartyTarget:
  case Kind::Actor:
    return glacier::tr("Actor");
  case Kind::Class:
    return glacier::tr("Class");
  case Kind::Skill:
    return glacier::tr("Skill");
  case Kind::Item:
    return glacier::tr("Item");
  case Kind::Weapon:
    return glacier::tr("Weapon");
  case Kind::Armor:
    return glacier::tr("Armor");
  case Kind::CommonEvent:
    return glacier::tr("Common Event");
  case Kind::Enemy:
    return glacier::tr("Enemy");
  case Kind::Animation:
    return glacier::tr("Animation");
  case Kind::Troop:
    return glacier::tr("Troop");
  case Kind::Tileset:
    return glacier::tr("Tileset");
  case Kind::State:
    return glacier::tr("State");
  }

  return {};
}

} // namespace

std::optional<CommandReference::Kind> CommandReference::gameDataKind(GameDataType type) {
  switch (type) {
  case GameDataType::Item:
    return CommandReference::Kind::Item;
  case GameDataType::Weapon:
    return CommandReference::Kind::Weapon;
  case GameDataType::Armor:
    return CommandReference::Kind::Armor;
  case GameDataType::Actor:
    return CommandReference::Kind::Actor;
  default:
    return std::nullopt;
  }
}

std::optional<std::string> CommandReference::controlCaption(const EventPageExtras* page, int id, bool variable) {
  if (page != nullptr) {
    return page->controlLabel(id, variable);
  }

  return caption({.kind = variable ? Kind::Variable : Kind::Switch}, id);
}

void CommandReference::openControl(ObjectPicker& picker, EventPageExtras* page, int id, bool variable) {
  if (page != nullptr) {
    page->openControlPicker(picker, id, variable);
    return;
  }

  open(picker, {.kind = variable ? Kind::Variable : Kind::Switch}, id, false);
}

void CommandReference::bind(FormBindings& form, std::string_view id, Kind kind) {
  m_kind = kind;
  form.bind(m_id, id);
  form.bind(m_button, std::format("{}Picker", id));
  if (m_id == nullptr || m_button == nullptr) {
    return;
  }

  m_id->setRange(1, ObjectLimits::UNLIMITED);
  m_button->clicked.connect([this] {
    requested.emit();
  });

  m_id->valueChanged.connect([this](int) {
    refresh();
    changed.emit();
  });
}

void CommandReference::load(int id) {
  if (value() != id) {
    m_id->setValue(id);
  } else {
    refresh();
  }
}

std::optional<std::string> CommandReference::caption(Source source, int id) {
  // Do not keep pointers into the database across reloads.
  bool available = false;
  std::string name;
  visit(source, [&](int key, std::string_view label) {
    available = true;
    if (source.kind == Kind::PartyTarget && id == 0) {
      return true;
    }

    if (key != id) {
      return false;
    }

    name = label;
    return true;
  });

  if (!available) {
    return std::nullopt;
  }

  if (source.kind == Kind::PartyTarget && id == 0) {
    return glacier::tr("Entire Party");
  }

  if (source.kind == Kind::EquipmentItem && id == 0) {
    return name;
  }

  return Database::nameAndId(name, id);
}

void CommandReference::refresh() {
  const auto label = caption({.kind = m_kind}, value());
  m_caption = label.value_or(std::string{});
  m_button->setVisible(label.has_value());
  m_id->setVisible(!label);
  setEnabled(m_id->isEnabled(), m_hideDisabled);
}

void CommandReference::setEnabled(bool enabled, bool hideDisabled) {
  m_hideDisabled = hideDisabled;
  m_id->setEnabled(enabled);
  m_button->setEnabled(enabled);
  m_button->setText(enabled || !hideDisabled ? m_caption : std::string{});
}

void CommandReference::open(ObjectPicker& picker, bool grouped) const {
  open(picker, {.kind = m_kind}, value(), grouped);
}

void CommandReference::open(ObjectPicker& picker, Source source, int id, bool grouped) {
  ObjectPicker::Objects names;
  if (source.kind == Kind::PartyTarget) {
    names.emplace(0, glacier::tr("Entire Party"));
  }

  visit(source, [&](int key, std::string_view label) {
    names.try_emplace(key, label);
    return false;
  });

  // Pasted commands may point to records absent from this project. Selecting
  // the original reference should not replace it with the first available ID.
  names.try_emplace(id, std::string{});
  picker.open(title(source.kind), std::move(names), id, grouped);
}

void CommandReference::accept(int id) {
  if (value() == id) {
    refresh();
    return;
  }

  if (contains({.kind = m_kind}, id)) {
    m_id->setValue(id);
  } else {
    refresh();
  }
}

bool CommandReference::contains(Source source, int id) {
  // The picker owns a snapshot. Only apply targets still present in the project.
  if (source.kind == Kind::PartyTarget && id == 0) {
    return true;
  }

  bool found = false;
  visit(source, [&](int key, std::string_view) {
    found = key == id;
    return found;
  });

  return found;
}
} // namespace editor
