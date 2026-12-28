#include "Editor/Map/Commands/CommandReference.hpp"
#include "Database/Database.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/Picker/ObjectPicker.hpp"
#include "Editor/Project/ObjectLimitsPriv.hpp"
#include "Editor/Widgets/EllipsisButton.hpp"
#include <optional>
#include <utility>

namespace editor {
namespace {
using Kind = CommandReference::Kind;

template <class Visitor>
void visit(Kind kind, Visitor&& visitor) {
  auto* db = Database::instance();
  if (!db) {
    return;
  }

  switch (kind) {
  case Kind::Actor:
    if (db->actors) {
      visitor(db->actors->actorList());
    }

    break;
  case Kind::Class:
    if (db->classes) {
      visitor(db->classes->classes());
    }

    break;
  case Kind::Skill:
    if (db->skills) {
      visitor(db->skills->skills());
    }

    break;
  case Kind::Item:
    if (db->items) {
      visitor(db->items->items());
    }

    break;
  case Kind::Weapon:
    if (db->weapons) {
      visitor(db->weapons->weapons());
    }

    break;
  case Kind::Armor:
    if (db->armors) {
      visitor(db->armors->armors());
    }

    break;
  case Kind::State:
    if (db->states) {
      visitor(db->states->states());
    }

    break;
  }
}

std::string title(Kind kind) {
  switch (kind) {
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

template <class Record>
bool valid(const Record& record) {
  return record.isValid() && record.id() > 0 && record.id() <= ObjectLimits::UNLIMITED;
}
} // namespace

void CommandReference::bind(FormBindings& form, std::string_view id, Kind kind) {
  m_kind = kind;
  form.bind(m_id, id);
  form.bind(m_button, std::format("{}Picker", id));
  if (!m_id || !m_button) {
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
  visit(kind, [&](const auto& records) {
    for (const auto& row : records) {
      if (!valid(row)) {
        continue;
      }

      available = true;
      if (row.id() == id) {
        name = row.name();
        break;
      }
    }
  });

  if (!available) {
    return std::nullopt;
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
  visit(kind, [&](const auto& records) {
    for (const auto& row : records) {
      if (valid(row)) {
        names.try_emplace(row.id(), row.name());
      }
    }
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
  bool found = false;
  visit(kind, [&](const auto& records) {
    found = std::ranges::any_of(records, [&](const auto& row) {
      return valid(row) && row.id() == id;
    });
  });

  return found;
}
} // namespace editor
