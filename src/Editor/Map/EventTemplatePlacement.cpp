#include "Editor/Map/EventTemplatePlacement.hpp"

#include "Database/Globals.hpp"
#include "Database/JsonInteger.hpp"
#include "Database/MergeEventSlots.hpp"
#include "Database/TemplateCommands.hpp"
#include "Editor/Map/EventExtensions.hpp"
#include "Editor/Map/EventTemplateDialog.hpp"
#include "Editor/Map/EventTemplateSave.hpp"
#include "Editor/Project/ObjectLimitsPriv.hpp"
#include "Editor/Project/Project.hpp"
#include "Editor/Project/ProjectExtensions.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"

#include <magic_enum/magic_enum.hpp>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace editor {
using glacier::tr;

bool EventTemplatePlacement::isOpen() const {
  return m_save != nullptr || m_picker.isOpen() || m_properties.isOpen();
}

bool EventTemplatePlacement::available() const {
  return m_map != nullptr && m_map->path == m_path && projectExtensionsEnabled(m_path.parent_path().parent_path()) && m_column >= 0 && m_column < m_map->document.width && m_row >= 0 &&
         m_row < m_map->document.height && m_map->eventAt(m_column, m_row) < 0;
}

void EventTemplatePlacement::open(MapState& map, int cell, EventExtensions::TemplateTarget target, bool grouped) {
  if (isOpen() || cell < 0 || map.document.width <= 0) {
    return;
  }

  m_map = &map;
  m_path = map.path;
  m_column = cell % map.document.width;
  m_row = cell / map.document.width;
  if (!available()) {
    failed.emit(tr("Select an empty map tile first."));
    return;
  }

  // Slot zero is the save picker's append action.
  target.names.erase(0);
  if (!target.load || target.names.empty()) {
    failed.emit(target.error.empty() ? tr("No event templates are available.") : target.error);
    return;
  }

  const int first = target.names.begin()->first;
  m_picker.open(tr("Insert Event Template"), std::move(target.names), first, grouped);
  if (!m_picker.isOpen()) {
    failed.emit(tr("Unable to open the template picker."));
    return;
  }

  target.save = {};
  m_target = std::move(target);
}

void EventTemplatePlacement::save(MapState& map, int row, EventExtensions::TemplateTarget target, bool grouped) {
  if (isOpen() || row < 0 || std::cmp_greater_equal(row, map.actors.size()) || map.actors.at(row).id <= 0) {
    return;
  }

  if (!target.save) {
    failed.emit(target.error.empty() ? tr("Unable to save the event template.") : target.error);
    return;
  }

  const int id = map.actors.at(row).id;
  target.save = [&map, path = map.path, id, save = std::move(target.save)](int slot, std::string_view name, const Json& event) -> std::string {
    if (map.path != path || !projectExtensionsEnabled(path.parent_path().parent_path()) || std::cmp_greater_equal(id, map.eventRecords().size()) || map.eventData(id) != event) {
      return tr("The event changed. Choose again.");
    }

    return save(slot, name, event);
  };

  auto dialog = std::make_unique<EventTemplateSave>();
  if (!dialog->open(std::move(target), map.eventData(id), grouped)) {
    failed.emit(tr("Unable to open the template picker."));
    return;
  }

  dialog->accepted.connect([this] {
    saved.emit();
  });
  m_save = std::move(dialog);
}

void EventTemplatePlacement::choose(int slot) {
  if (!available()) {
    failed.emit(tr("The selected tile is no longer available."));
    return;
  }

  auto event = m_target.load(slot);
  if (!rpgm::TemplateCommands::validEvent(event)) {
    failed.emit(tr("Invalid event template. Choose a template again."));
    return;
  }

  const auto& page = event.at("pages").front();
  Direction direction = Direction::Down;
  if (page.contains("image")) {
    const auto& image = page.at("image");
    if (image.contains("direction") && rpgm::fitsInt(image.at("direction"))) {
      direction = magic_enum::enum_cast<Direction>(image.at("direction").get<int>()).value_or(Direction::Down);
    }
  }

  const int limit = ObjectLimits(m_path.parent_path()).maximum("events", rpgm::MergeEventSlots::MAX_MANUAL_SLOT);
  EventTemplateDialog::Properties defaults{.slot = m_map->nextEventId(), .name = event.value("name", ""), .note = event.value("note", ""), .direction = direction};
  if (defaults.slot > limit) {
    failed.emit(tr("No free event IDs are available."));
    return;
  }

  auto insert = [this, slot, event = std::move(event)](EventTemplateDialog::Properties fields) -> std::string {
    if (!available() || m_target.load(slot) != event) {
      return tr("The map or template changed. Choose again.");
    }

    auto draft = event;
    draft.update(Json{{"name", std::move(fields.name)}, {"note", std::move(fields.note)}});
    std::vector<std::string> warnings;
    if (!m_map->insertEventTemplate(std::move(draft), fields.slot, m_column, m_row, fields.direction, warnings)) {
      return tr("Unable to insert the event at this ID.");
    }

    inserted.emit(fields.slot, warnings);
    return {};
  };

  if (!m_properties.open(std::move(defaults), limit, std::move(insert))) {
    failed.emit(tr("Unable to open template properties."));
  }
}

void EventTemplatePlacement::handle(const glacier::render::InputEvent& event, glacier::Rect viewport) {
  if (m_save) {
    m_save->handle(event, viewport);
    if (!m_save->active()) {
      m_save.reset();
    }
  } else if (m_picker.isOpen()) {
    m_picker.handle(event);
    if (!m_picker.isOpen() && m_picker.result() == glacier::DialogCode::Accepted) {
      choose(m_picker.selectedId());
    }
  } else if (m_properties.isOpen()) {
    m_properties.handle(event, viewport);
  }

  if (!isOpen()) {
    m_target = {};
    m_map = nullptr;
  }
}

void EventTemplatePlacement::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (m_save) {
    m_save->render(renderer, theme);
  } else if (m_picker.isOpen()) {
    m_picker.render(renderer, theme);
  } else if (m_properties.isOpen()) {
    m_properties.render(renderer, theme);
  }
}
} // namespace editor
