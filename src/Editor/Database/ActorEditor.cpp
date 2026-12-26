#if !ORE_COMPILE_LAYOUTS
#include "glacier/core/Resource.hpp"
#endif

#include "Editor/Database/ActorEditor.hpp"
#include "Editor/Database/EffectList.hpp"
#include "Editor/Database/RecordPanel.hpp"
#include "Editor/Widgets/CheckerboardButton.hpp"
#include "glacier/util/Math.hpp"
#if ORE_LIVE_LAYOUTS
#include "Editor/App/LiveLayouts.hpp"
#endif
#include "Database/DatabaseDocuments.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/Globals.hpp"
#include "Editor/App/Managers/ClipboardManager.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "glacier/core/Translation.hpp"

#include <algorithm>
#include <cstddef>
#include <format>
#include <iterator>
#include <limits>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#if ORE_COMPILE_LAYOUTS
#include "Editor/Database/ActorGeneral.ui.hpp"
#endif

namespace editor {
using glacier::tr;

namespace {
using Json = nlohmann::ordered_json;

const Json& field(const Json& record, std::string_view key) {
  static const Json absent;
  const auto it = record.find(key);
  return it == record.end() ? absent : *it;
}

const Json& records(const rpgm::DatabaseDocuments::Input& source) {
  static const Json empty = Json::array();
  return source && source->value().is_array() ? source->value() : empty;
}

int number(const Json& value) {
  return value.is_number_integer() && value >= 0 && value <= std::numeric_limits<int>::max() ? value.get<int>() : 0;
}

std::string recordName(const Json& record) {
  const auto& name = field(record, "name");
  return name.is_string() ? name.get<std::string>() : std::string{};
}

// Evaluate against the current unsaved actor, including an edited class.
bool hasTrait(const ProjectFiles::ActorDocument::Record& actor, const Json& jobs, TraitCode code, int id) {
  const auto matches = [=](const Json& trait) {
    return number(field(trait, "code")) == int(code) && number(field(trait, "dataId")) == id;
  };

  if (std::ranges::any_of(actor.traits(), matches)) {
    return true;
  }

  return size_t(actor.classId) < jobs.size() && std::ranges::any_of(field(jobs[actor.classId], "traits"), matches);
}

int equipmentType(const ProjectFiles::ActorDocument::Record& actor, const Json& jobs, int slot) {
  return slot == 1 && hasTrait(actor, jobs, TraitCode::Slot_Type, 1) ? 1 : slot + 1;
}

void fitCells(glacier::Widget& parent) {
  for (const auto& child : parent.children()) {
    if (auto* widget = dynamic_cast<glacier::Widget*>(child.get())) {
      widget->setSizePolicy(glacier::SizePolicy::ignored());
      if (widget->layout()) {
        fitCells(*widget);
      }
    }
  }
}
} // namespace

ActorEditor::ActorEditor(std::shared_ptr<EffectChoices> choices) {
  m_form = emplaceChild<glacier::JsonLayout>();
  auto& factory = m_form->factory();
  factory.registerNative<CheckerboardButton, EffectList, RecordPanel>();
  factory.overrideCreator("EffectList", [choices](glacier::Widget& parent, const glacier::WidgetFactory::Properties&) {
    return glacier::WidgetFactory::describe(*parent.emplaceChild<EffectList>(choices));
  });

  glacier::DiagnosticBag diagnostics;
#if ORE_COMPILE_LAYOUTS
  if (!m_form->load(glacier::generated::ACTOR_GENERAL, diagnostics)) {
    return;
  }
#else
  const auto bytes = glacier::Resource::read(":/assets/layouts/ActorGeneral.json");
  if (!bytes || !m_form->load(std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), diagnostics)) {
    return;
  }
#endif
#if ORE_LIVE_LAYOUTS
  LiveLayouts::track(*m_form, "ActorGeneral");
#endif
  fitCells(*m_form->rootWidget());
  m_column = dynamic_cast<RecordPanel*>(m_form->widget("actorRecords"));
  m_list = m_column != nullptr ? m_column->bind("actorList") : nullptr;
  if (m_list == nullptr || m_form->widget("actorFields") == nullptr || m_form->widget("actorDetails") == nullptr) {
    diagnostics.error("{}", glacier::tr("Missing or invalid controls in ActorGeneral.json"));
    return;
  }

  m_traits = dynamic_cast<EffectList*>(m_form->widget("traits"));
  m_equipment = dynamic_cast<glacier::TableView*>(m_form->widget("equips"));
  m_faceIndex = dynamic_cast<glacier::SpinBox*>(m_form->widget("faceIndex"));
  m_face = dynamic_cast<CheckerboardButton*>(m_form->widget("face"));
  m_character = dynamic_cast<CheckerboardButton*>(m_form->widget("character"));
  m_battler = dynamic_cast<CheckerboardButton*>(m_form->widget("battler"));
  m_name = dynamic_cast<glacier::LineEdit*>(m_form->widget("name"));
  m_nickname = dynamic_cast<glacier::LineEdit*>(m_form->widget("nickname"));
  m_profile = dynamic_cast<glacier::ScriptEditor*>(m_form->widget("profile"));
  m_note = dynamic_cast<glacier::ScriptEditor*>(m_form->widget("note"));
  m_class = dynamic_cast<glacier::ComboBox*>(m_form->widget("classId"));
  m_initial = dynamic_cast<glacier::SpinBox*>(m_form->widget("initialLevel"));
  m_maximum = dynamic_cast<glacier::SpinBox*>(m_form->widget("maxLevel"));
  if (!m_name || !m_nickname || !m_profile || !m_note || !m_class || !m_initial || !m_maximum || !m_traits || !m_equipment || !m_faceIndex || !m_face || !m_character || !m_battler) {
    diagnostics.error("{}", glacier::tr("Missing or invalid controls in ActorGeneral.json"));
    return;
  }

  const auto translate = [this] {
    m_column->setTitle(glacier::tr("Actors"));
    m_equipment->setHeaders({glacier::tr("Type"), glacier::tr("Equipment Item")});
    if (m_row >= 0) {
      showEquipment();
    }
  };

  translate();
  m_translation = glacier::translations().changed.connectScoped(translate);
  m_equipment->setColumnsResizable(true);
  m_equipment->setFirstColumnWidth(106);
  m_faceIndex->setRange(1, 8);
  m_faceIndex->valueChanged.connect([this](int value) {
    if (m_updating || m_row < 0) {
      return;
    }

    const auto name = m_document.records()[m_row].image(Graphic::Face);
    if (!name.empty() && m_document.setImage(m_row, Graphic::Face, name, value - 1)) {
      m_refreshGraphics = true;
      markChanged();
    }
  });

  m_face->clicked.connect([this] {
    openImage(Graphic::Face);
  });

  m_character->clicked.connect([this] {
    openImage(Graphic::Character);
  });

  m_battler->clicked.connect([this] {
    openImage(Graphic::Battler);
  });

  m_imagePicker.accepted.connect([this] {
    const int index = m_graphic == Graphic::Character ? number(field(m_imagePicker.image(), "characterIndex")) : m_graphic == Graphic::Face ? m_imagePicker.faceIndex() : 0;
    if (m_row >= 0 && m_document.setImage(m_row, m_graphic, m_imagePicker.selectedImage(), index)) {
      m_refreshGraphics = true;
      markChanged();
    }
  });

  m_equipmentPicker.accepted.connect([this] {
    if (m_row >= 0 && m_document.setEquipment(m_row, m_equipmentSlot, m_equipmentPicker.selectedId(), m_equipment->rowCount())) {
      showEquipment();
      markChanged();
    }
  });

  m_traits->changed.connect([this](Json traits) {
    if (!m_updating && m_row >= 0 && m_document.setTraits(m_row, std::move(traits))) {
      showEquipment();
      markChanged();
    }
  });

  m_ready = true;
  m_list->rowSelected.connect([this](int row) {
    if (!m_updating && row >= 0 && row < int(m_visible.size())) {
      populate(m_visible[row]);
    }
  });

  for (auto* input : {m_name, m_nickname}) {
    input->textChanged.connect([this](auto) {
      updateRecord();
    });
  }

  for (auto* input : {m_profile, m_note}) {
    input->textChanged.connect([this](auto) {
      updateRecord();
    });
  }

  for (auto* input : {m_initial, m_maximum}) {
    input->valueChanged.connect([this](int) {
      updateRecord();
    });
  }

  m_class->currentIndexChanged.connect([this](int) {
    updateRecord();
  });
}

bool ActorEditor::load(const std::filesystem::path& file, bool reload) {
  if (!m_ready || !m_document.load(file, reload)) {
    return false;
  }

  m_row = -1;
  m_data = file.parent_path();
  m_jobs = rpgm::databaseInput(m_data / rpgm::files::CLASSES);
  m_weapons.reset();
  m_armors.reset();
  // Standalone actor forms never need the common-event index. The full
  // database window already seeds shared choices through ItemEditor.
  const Json noEvents = Json::array();
  m_traits->setProject(m_data, m_traits->choices()->names().empty() ? &noEvents : nullptr);
  refreshCatalogues();
  refresh(0);
  return true;
}

const Json& ActorEditor::classes() const {
  const auto* rows = m_catalogue ? m_catalogue("classes") : nullptr;
  return rows != nullptr && rows->is_array() ? *rows : records(m_jobs);
}

const Json& ActorEditor::equipment(bool weapon) {
  const auto* rows = m_catalogue ? m_catalogue(weapon ? "weapons" : "armors") : nullptr;
  if (rows != nullptr && rows->is_array()) {
    return *rows;
  }

  auto& source = weapon ? m_weapons : m_armors;
  if (!source) {
    source = rpgm::databaseInput(m_data / (weapon ? rpgm::files::WEAPONS : rpgm::files::ARMORS));
  }

  return records(source);
}

void ActorEditor::refreshCatalogues() {
  if (!m_ready || m_data.empty()) {
    return;
  }

  const auto& jobs = classes();
  std::vector<std::string> names;
  std::unordered_set<int> known;
  m_classes.clear();
  for (std::size_t index = 1; index < jobs.size(); ++index) {
    const auto& job = jobs.at(index);
    if (!field(job, "name").is_string()) {
      continue;
    }

    const auto id = static_cast<int>(index);
    known.insert(id);
    m_classes.push_back(id);
    names.push_back(std::format("{:04}: {}", id, recordName(job)));
  }

  // Preserve missing class IDs without scanning the full class list per actor.
  for (const auto& actor : m_document.records()) {
    if (known.insert(actor.classId).second) {
      m_classes.push_back(actor.classId);
      names.push_back(std::format("{:04}", actor.classId));
    }
  }

  const bool updating = std::exchange(m_updating, true);
  m_class->setItems(std::move(names));
  if (m_row >= 0 && m_row < std::ssize(m_document.records())) {
    const int id = m_document.records().at(static_cast<std::size_t>(m_row)).classId;
    const auto selected = std::ranges::find(m_classes, id);
    m_class->setCurrentIndex(static_cast<int>(selected - m_classes.begin()));
    showEquipment();
  }

  m_updating = updating;
}

std::string_view ActorEditor::name() const {
  if (m_row < 0) {
    return {};
  }

  return m_document.records()[m_row].name;
}

std::string ActorEditor::rowName(int row, bool showStatus) const {
  const auto& actor = m_document.records()[row];
  return std::format("{:04}: {}{}", actor.index, actor.name, showStatus && m_document.isRecordModified(row) ? "*" : "");
}

void ActorEditor::filter(std::string_view query, bool nameOnly) {
  if (m_query == query && m_nameOnly == nameOnly) {
    return;
  }

  m_query = query;
  m_nameOnly = nameOnly;
  refresh(m_row);
}

bool ActorEditor::hasTraitReference(int id, int trait) const {
  if (!m_ready || id <= 0 || trait < 0) {
    return false;
  }

  const auto& records = m_document.records();
  const auto found = std::ranges::find_if(records, [id](const auto& actor) {
    return std::cmp_equal(actor.index, id);
  });

  if (found == records.end()) {
    return false;
  }

  const auto& traits = found->traits();
  return traits.is_array() && std::cmp_less(trait, traits.size());
}

bool ActorEditor::selectTrait(int id, int trait) {
  if (!hasTraitReference(id, trait)) {
    return false;
  }

  const auto& records = m_document.records();
  const auto found = std::ranges::find_if(m_visible, [&](int row) {
    return std::cmp_equal(records.at(static_cast<std::size_t>(row)).index, id);
  });

  if (found == m_visible.end()) {
    return false;
  }

  const int row = static_cast<int>(found - m_visible.begin());
  m_list->setSelectedRow(row);
  m_list->scrollToRow(row);
  return m_traits->selectEntry(trait);
}

void ActorEditor::refresh(int row) {
  m_updating = true;
  m_list->clearRows();
  m_visible.clear();
  int selected = 0;
  for (int i = 0; i < int(m_document.records().size()); ++i) {
    if (!m_query.empty() && !(m_nameOnly ? m_document.records()[i].name : rowName(i, false)).contains(m_query)) {
      continue;
    }

    if (row == i) {
      selected = int(m_visible.size());
    }

    m_visible.push_back(i);
    m_list->addRow({rowName(i)});
  }

  if (!m_visible.empty()) {
    m_list->setSelectedRow(selected);
    m_list->scrollToRow(selected);
  }

  m_updating = false;
  populate(m_visible.empty() ? -1 : m_visible[selected]);
}

void ActorEditor::populate(int row) {
  m_row = row;
  m_form->widget("actorFields")->setVisible(row >= 0);
  m_form->widget("actorDetails")->setVisible(row >= 0);
  hidePopup();
  if (row < 0) {
    return;
  }

  m_updating = true;
  const auto& actor = m_document.records()[row];
  m_name->setText(actor.name);
  m_nickname->setText(actor.nickname);
  m_profile->setText(actor.profile);
  m_note->setText(actor.note);
  m_initial->setRange(1, actor.maxLevel);
  m_initial->setValue(actor.initialLevel);
  m_maximum->setRange(actor.initialLevel, 99);
  m_maximum->setValue(actor.maxLevel);
  const auto index = std::ranges::find(m_classes, actor.classId) - m_classes.begin();
  if (index == std::ssize(m_classes)) {
    // A pasted actor can refer to a class absent from this project.
    m_classes.push_back(actor.classId);
    auto names = m_class->items();
    names.push_back(std::format("{:04}", actor.classId));
    m_class->setItems(std::move(names));
  }

  m_class->setCurrentIndex(int(index));
  m_traits->setEntries(true, actor.traits());
  m_refreshGraphics = true;
  m_updating = false;
}

void ActorEditor::updateRecord() {
  if (m_updating || m_row < 0 || m_class->currentIndex() < 0) {
    return;
  }

  auto actor = m_document.records()[m_row];
  actor.name = m_name->text();
  actor.nickname = m_nickname->text();
  actor.profile = m_profile->text();
  actor.note = m_note->text();
  actor.initialLevel = m_initial->value();
  actor.maxLevel = m_maximum->value();
  const bool classChanged = actor.classId != m_classes[m_class->currentIndex()];
  actor.classId = m_classes[m_class->currentIndex()];
  if (m_document.update(m_row, std::move(actor))) {
    if (classChanged) {
      showEquipment();
    }

    markChanged();
    m_initial->setRange(1, m_maximum->value());
    m_maximum->setRange(m_initial->value(), 99);
  }
}

bool ActorEditor::setMaximum(int count) {
  if (!m_ready || !m_document.setMaximum(count)) {
    return false;
  }

  const int last = static_cast<int>(m_document.records().size()) - 1;
  refresh(glacier::util::min(m_row, last));
  return true;
}

void ActorEditor::undo(bool redo) {
  if (const int row = m_document.undo(redo); row >= 0) {
    refresh(row);
  }
}

bool ActorEditor::save() {
  if (!m_document.isModified()) {
    return true;
  }

  if (!m_document.save()) {
    return false;
  }

  refreshMarkers();
  return true;
}

void ActorEditor::refreshMarkers() {
  // Keep the current selection and scroll position while clearing markers.
  for (size_t row = 0; row < m_visible.size(); ++row) {
    m_list->setCellText(static_cast<int>(row), 0, rowName(m_visible.at(row)));
  }
}

void ActorEditor::discard() {
  m_document.discard();
  refresh(m_row);
}

void ActorEditor::setGeometry(const glacier::Rect& area) {
  glacier::Widget::setGeometry(area);
  if (m_column != nullptr) {
    m_column->fit(area.width);
  }

  m_form->setGeometry(area);
}

bool ActorEditor::handle(glacier::render::Renderer& renderer, const glacier::render::InputEvent& event, glacier::Vec2 cursor) {
  using enum glacier::render::InputEventType;
  if (!m_ready || !isVisible()) {
    return false;
  }

  if (m_imagePicker.isOpen()) {
    m_imagePicker.handle(event);
    return true;
  }

  if (m_equipmentPicker.isOpen()) {
    m_equipmentPicker.handle(event);
    return true;
  }

  if (m_row >= 0 && m_traits->handle(renderer, event, cursor)) {
    return true;
  }

  if (m_row >= 0 && m_equipment->handleScrollBarEvent(event)) {
    return true;
  }

  if (m_row >= 0 && m_equipment->isFocused() && (event.type == KeyEnter || event.type == KeySpace)) {
    editEquipment(m_equipment->selectedRow());
    return true;
  }

  if (m_row >= 0 && m_list->isFocused() && (event.type == KeyCopy || event.type == KeyPaste || event.type == KeyCut)) {
    auto& clipboard = ::ClipboardManager::instance();
    constexpr auto kind = ::ClipboardManager::Kind::Actors;
    if (event.type == KeyPaste) {
      if (const auto actors = clipboard.get(kind); actors && (m_query.empty() || actors->size() == 1) && m_document.paste(m_row, *actors)) {
        refresh(m_row);
      }
    } else {
      const bool copied = clipboard.set(kind, m_document.copy(m_row));
      if (event.type == KeyCut && copied && m_document.clear(m_row)) {
        refresh(m_row);
      }
    }

    return true;
  }

  if (m_list->handleScrollBarEvent(event)) {
    return true;
  }

  if (event.type == MouseWheel && m_row >= 0 &&
      (m_initial->handleWheel(event.y, cursor) || m_maximum->handleWheel(event.y, cursor) || m_faceIndex->handleWheel(event.y, cursor) || m_equipment->handleWheel(event.y, cursor))) {
    return true;
  }

  if (event.type == MouseWheel && m_list->handleWheel(event.y, cursor)) {
    return true;
  }

  if (event.type == MouseMove) {
    m_list->handleMouseMove(cursor);
    if (m_row >= 0) {
      m_equipment->handleMouseMove(cursor);
      m_faceIndex->handleMouseMove(cursor);
      for (auto* button : {m_face, m_character, m_battler}) {
        button->setHovered(button->geometry().contains(cursor));
      }

      m_initial->handleMouseMove(cursor);
      m_maximum->handleMouseMove(cursor);
      for (auto* input : std::array<glacier::Widget*, 3>{m_class, m_name, m_nickname}) {
        input->setHovered(input->geometry().contains(cursor));
      }
    }
  }

  if (event.type == MouseDown && event.button == 1) {
    if (m_list->handleClick(cursor)) {
      return true;
    }

    if (m_row < 0) {
      return false;
    }

    if (m_equipment->handleClick(cursor, event.clicks)) {
      if (event.clicks >= 2) {
        editEquipment(m_equipment->rowAt(cursor));
      }

      return true;
    }

    for (auto* button : {m_face, m_character, m_battler}) {
      if (button->geometry().contains(cursor)) {
        button->click();
        return true;
      }
    }

    if (m_class->geometry().contains(cursor)) {
      m_class->showPopup(renderer);
      return true;
    }

    if (m_initial->handleClick(cursor) || m_maximum->handleClick(cursor) || m_faceIndex->handleClick(cursor)) {
      return true;
    }
  }

  if (m_row < 0) {
    return false;
  }

  for (auto* input : {m_profile, m_note}) {
    if (input->isFocused() && input->handleEvent(event)) {
      return true;
    }
  }

  return false;
}

void ActorEditor::markChanged() {
  m_list->setCellText(m_list->selectedRow(), 0, rowName(m_row));
}

void ActorEditor::paint(glacier::render::Renderer&, const glacier::Theme&) {
  // Hidden pages are populated during project loading. Wait until the
  // actor is on screen before requesting any images from the cache.
  if (!m_ready || m_row < 0 || !m_refreshGraphics) {
    return;
  }

  m_refreshGraphics = false;
  showImages();
  showEquipment();
}

void ActorEditor::showImages() {
  const auto& actor = m_document.records()[m_row];
  auto* resources = ResourceManager::instance();
  const auto face = actor.image(Graphic::Face);
  const int faceIndex = actor.imageIndex(Graphic::Face);
  m_updating = true;
  m_faceIndex->setEnabled(!face.empty());
  m_faceIndex->setValue(faceIndex + 1);
  m_updating = false;
  m_face->setImage(face.empty() ? glacier::Image{} : resources->loadFaceImage(face), {float(faceIndex % 4) / 4, float(faceIndex / 4) / 2, .25f, .5f});
  const auto character = actor.image(Graphic::Character);
  const bool single = ResourceManager::characterPrefix(character).contains('$');
  const int index = single ? 0 : actor.imageIndex(Graphic::Character);
  const float columns = single ? 3.f : 12.f;
  const float rows = single ? 4.f : 8.f;
  const glacier::Rect standing{float(index % 4 * 3 + 1) / columns, float(index / 4 * 4) / rows, 1.f / columns, 1.f / rows};
  m_character->setImage(character.empty() ? glacier::Image{} : resources->loadCharacterImage(character).withFilter(glacier::render::TextureFilter::Nearest), standing);
  const auto battler = actor.image(Graphic::Battler);
  m_battler->setImage(battler.empty() ? glacier::Image{} : resources->loadSVActorImage(battler).withFilter(glacier::render::TextureFilter::Nearest), {0, 0, 1.f / 9, 1.f / 6});
}

void ActorEditor::openImage(Graphic graphic) {
  if (m_row < 0) {
    return;
  }

  m_graphic = graphic;
  const auto& actor = m_document.records()[m_row];
  if (graphic == Graphic::Character) {
    m_imagePicker.openCharacter({{"characterName", actor.image(graphic)}, {"characterIndex", actor.imageIndex(graphic)}, {"direction", 2}, {"pattern", 1}});
  } else if (graphic == Graphic::Face) {
    m_imagePicker.openFace(actor.image(graphic), actor.imageIndex(graphic));
  } else {
    m_imagePicker.open("sv_actors", actor.image(graphic));
  }
}

void ActorEditor::showEquipment() {
  const auto& actor = m_document.records().at(static_cast<std::size_t>(m_row));
  const auto previous = m_equipment->selectedRow();
  m_equipment->clearRows();
  const auto& choices = m_traits->choices()->names();
  const auto types = choices.find("equipTypes");
  if (types == choices.end()) {
    return;
  }

  const auto& names = types->second;
  const auto& jobs = classes();
  for (int slot = 0; slot + 1 < std::ssize(names); ++slot) {
    const auto type = equipmentType(actor, jobs, slot);
    const auto id = actor.equipment(slot);
    std::string name = glacier::tr("None");
    if (id > 0) {
      const auto& items = equipment(type == 1);
      name = std::cmp_less(id, items.size()) ? recordName(items.at(static_cast<std::size_t>(id))) : std::string{};
      if (name.empty()) {
        name = std::format("#{}", id);
      }
    }

    m_equipment->addRow({names.at(static_cast<std::size_t>(type)), name});
  }

  if (previous >= 0 && previous < m_equipment->rowCount()) {
    m_equipment->setSelectedRow(previous);
  }
}

void ActorEditor::editEquipment(int slot) {
  if (m_row < 0 || slot < 0 || slot >= m_equipment->rowCount()) {
    return;
  }

  const auto& actor = m_document.records().at(static_cast<std::size_t>(m_row));
  const auto& jobs = classes();
  const int type = equipmentType(actor, jobs, slot);
  const bool weapon = type == 1;
  ObjectPicker::Objects entries{{0, glacier::tr("None")}};
  if (!hasTrait(actor, jobs, TraitCode::Seal_Equip, type)) {
    const auto& items = equipment(weapon);
    for (int id = 1; id < std::ssize(items); ++id) {
      const auto& item = items.at(static_cast<std::size_t>(id));
      if (!item.is_object() || (!weapon && number(field(item, "etypeId")) != type)) {
        continue;
      }

      const auto kind = number(field(item, weapon ? "wtypeId" : "atypeId"));
      if (kind != 0 && hasTrait(actor, jobs, weapon ? TraitCode::Equip_Weapon : TraitCode::Equip_Armor, kind)) {
        entries.emplace(id, recordName(item));
      }
    }
  }

  m_equipmentSlot = slot;
  m_equipmentPicker.open(glacier::tr("Select Equipment"), std::move(entries), actor.equipment(slot), false);
}

bool ActorEditor::editingOverlay() const {
  return m_ready && (m_imagePicker.isOpen() || m_equipmentPicker.isOpen() || m_traits->isEditing());
}

void ActorEditor::renderOverlay(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!m_ready) {
    return;
  }

  if (m_imagePicker.isOpen()) {
    m_imagePicker.render(renderer, theme);
  } else if (m_equipmentPicker.isOpen()) {
    m_equipmentPicker.render(renderer, theme);
  } else if (m_traits->isEditing()) {
    m_traits->renderOverlay(renderer, theme);
  }
}

void ActorEditor::hidePopup() {
  if (m_imagePicker.isOpen()) {
    m_imagePicker.reject();
  }

  if (m_equipmentPicker.isOpen()) {
    m_equipmentPicker.reject();
  }

  if (m_class) {
    m_class->hidePopup();
  }
}

void ActorEditor::pollPopups() {
  if (m_traits && m_traits->isEditing()) {
    m_traits->poll();
  }

  if (m_class) {
    m_class->pollPopupEvents();
  }
}

void ActorEditor::renderPopups(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (m_class) {
    m_class->renderPopup(renderer, theme);
  }
}
} // namespace editor
