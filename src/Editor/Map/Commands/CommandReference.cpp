#include "Editor/Map/Commands/CommandReference.hpp"
#include "Database/Database.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/Picker/ObjectPicker.hpp"
#include "Editor/Project/ObjectLimitsPriv.hpp"
#include "glacier/core/Translation.hpp"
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
void visit(Kind kind, const Visitor& visitor) {
  auto* db = Database::instance();
  if (!db) {
    return;
  }

  const auto records = [&](const auto& rows) {
    for (const auto& row : rows) {
      if (row.isValid() && row.id() > 0 && row.id() <= ObjectLimits::UNLIMITED && visitor(row.id(), row.name())) {
        break;
      }
    }
  };

  switch (kind) {
  case Kind::Variable:
    if (db->system) {
      const auto& names = db->system->variables();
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
  case Kind::State:
    if (db->states) {
      records(db->states->states());
    }

    break;
  }
}

std::string title(Kind kind) {
  switch (kind) {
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
  case Kind::State:
    return glacier::tr("State");
  }

  return {};
}

} // namespace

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

std::optional<std::string> CommandReference::caption(Kind kind, int id) {
  // Do not keep pointers into the database across reloads.
  bool available = false;
  std::string name;
  visit(kind, [&](int key, std::string_view label) {
    available = true;
    if (kind == Kind::PartyTarget && id == 0) {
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

  if (kind == Kind::PartyTarget && id == 0) {
    return glacier::tr("Entire Party");
  }

  return Database::nameAndId(name, id);
}

void CommandReference::refresh() {
  const auto label = caption(m_kind, value());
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
  open(picker, m_kind, value(), grouped);
}

void CommandReference::open(ObjectPicker& picker, Kind kind, int id, bool grouped) {
  ObjectPicker::Objects names;
  if (kind == Kind::PartyTarget) {
    names.emplace(0, glacier::tr("Entire Party"));
  }

  visit(kind, [&](int key, std::string_view label) {
    names.try_emplace(key, label);
    return false;
  });

  // Pasted commands may point to records absent from this project. Selecting
  // the original reference should not replace it with the first available ID.
  names.try_emplace(id, std::string{});
  picker.open(title(kind), std::move(names), id, grouped);
}

void CommandReference::accept(int id) {
  if (value() == id) {
    refresh();
    return;
  }

  if (contains(m_kind, id)) {
    m_id->setValue(id);
  } else {
    refresh();
  }
}

bool CommandReference::contains(Kind kind, int id) {
  // The picker owns a snapshot. Only apply targets still present in the project.
  if (kind == Kind::PartyTarget && id == 0) {
    return true;
  }

  bool found = false;
  visit(kind, [&](int key, std::string_view) {
    found = key == id;
    return found;
  });

  return found;
}
} // namespace editor
