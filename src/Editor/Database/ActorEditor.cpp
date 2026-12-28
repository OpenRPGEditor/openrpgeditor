#if !ORE_COMPILE_LAYOUTS
#include "glacier/core/Resource.hpp"
#endif

#include "Editor/Database/ActorEditor.hpp"
#include "Editor/Database/EffectList.hpp"
#include "Editor/Database/NumberEditorPriv.hpp"
#include "Editor/Database/RecordPanel.hpp"
#include "Editor/Widgets/CheckerboardButton.hpp"
#include "Editor/Widgets/FormInputPriv.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/input/TextEdit.hpp"
#include <array>
#if ORE_LIVE_LAYOUTS
#include "Editor/App/LiveLayouts.hpp"
#endif
#include "Editor/App/Managers/ClipboardManager.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/render/platform/RenderWindow.hpp"

#include <algorithm>
#include <cstddef>
#include <format>
#include <iterator>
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

std::string recordName(const Json& record) {
  const auto& name = field(record, "name");
  return name.is_string() ? name.get<std::string>() : std::string{};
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
  m_profile = dynamic_cast<glacier::TextEdit*>(m_form->widget("profile"));
  m_note = dynamic_cast<glacier::TextEdit*>(m_form->widget("note"));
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
    if (m_controller.row() >= 0) {
      showEquipment();
    }
  };

  translate();
  m_translation = glacier::translations().changed.connectScoped(translate);
  m_equipment->setColumnsResizable(true);
  m_equipment->setFirstColumnWidth(106);
  m_faceIndex->setRange(1, 8);
  m_faceIndex->valueChanged.connect([this](int value) {
    if (m_updating || m_controller.row() < 0) {
      return;
    }

    const auto name = m_controller.current().image(Graphic::Face);
    if (!name.empty() && m_controller.setImage(Graphic::Face, name, value - 1)) {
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
    m_controller.acceptImage(m_imagePicker.selectedImage(), m_imagePicker.faceIndex(), m_imagePicker.image());
    if (m_controller.row() >= 0) {
      syncFaceIndex();
      m_refreshGraphics = true;
      markChanged();
    }
  });

  m_imagePicker.rejected.connect([this] {
    m_controller.cancelImage();
  });

  m_equipmentPicker.accepted.connect([this] {
    if (m_controller.acceptEquipment(m_equipmentPicker.selectedId(), m_equipment->rowCount())) {
      showEquipment();
      markChanged();
    }
  });

  m_equipmentPicker.rejected.connect([this] {
    m_controller.cancelEquipment();
  });

  m_traits->changed.connect([this](Json traits) {
    if (!m_updating && m_controller.row() >= 0) {
      if (!m_controller.setTraits(std::move(traits))) {
        m_traits->setEntries(true, m_controller.bindTraits(), true);
      }

      showEquipment();
      markChanged();
    }
  });

  m_ready = true;
  m_list->rowSelected.connect([this](int row) {
    if (!m_updating && m_controller.select(row)) {
      populate();
    }
  });

  using Record = ActorController::Document::Record;
  const auto commit = [this](auto field, const auto& value) {
    if (m_updating || m_controller.row() < 0) {
      return;
    }

    if (m_controller.setField(field, value)) {
      markChanged();
    }

    syncFields(false);
  };

  const auto bindText = [commit](auto* input, std::string Record::* field) {
    input->textChanged.connect([commit, field](std::string_view text) {
      commit(field, text);
    });
  };

  bindText(m_name, &Record::name);
  bindText(m_nickname, &Record::nickname);
  bindText(m_profile, &Record::profile);
  bindText(m_note, &Record::note);

  m_initial->valueChanged.connect([commit](int value) {
    commit(&Record::initialLevel, value);
  });

  m_maximum->valueChanged.connect([commit](int value) {
    commit(&Record::maxLevel, value);
  });

  m_class->currentIndexChanged.connect([this, commit](int index) {
    if (!m_updating && m_controller.row() >= 0 && index >= 0 && std::cmp_less(index, m_classes.size())) {
      commit(&Record::classId, m_classes.at(static_cast<std::size_t>(index)));
      showEquipment();
    }
  });
}

bool ActorEditor::load(const std::filesystem::path& file, bool reload) {
  if (!m_ready) {
    return false;
  }

  if (!m_controller.load(file, reload)) {
    if (!reload) {
      refresh();
    }

    return false;
  }

  m_traitRow = -1;
  // Standalone actor forms never need the common-event index. The full
  // database window already seeds shared choices through ItemEditor.
  const Json noEvents = Json::array();
  m_traits->setProject(m_controller.directory(), m_traits->choices()->names().empty() ? &noEvents : nullptr);
  refreshCatalogues();
  refresh();
  return true;
}

const Json& ActorEditor::classes() const {
  return m_controller.classes();
}

void ActorEditor::refreshCatalogues() {
  if (!m_ready || m_controller.directory().empty()) {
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
  for (const auto& actor : m_controller.document().records()) {
    if (known.insert(actor.classId).second) {
      m_classes.push_back(actor.classId);
      names.push_back(std::format("{:04}", actor.classId));
    }
  }

  const bool updating = std::exchange(m_updating, true);
  m_class->setItems(std::move(names));
  if (m_controller.row() >= 0) {
    const int id = m_controller.current().classId;
    const auto selected = std::ranges::find(m_classes, id);
    m_class->setCurrentIndex(static_cast<int>(selected - m_classes.begin()));
    showEquipment();
  }

  m_updating = updating;
}

std::string_view ActorEditor::name() const {
  if (m_controller.row() < 0) {
    return {};
  }

  return m_controller.current().name;
}

void ActorEditor::filter(std::string_view query, bool nameOnly) {
  if (m_controller.filter(query, nameOnly)) {
    refresh();
  }
}

bool ActorEditor::hasTraitReference(int id, int trait) const {
  return m_ready && m_controller.hasTraitReference(id, trait);
}

bool ActorEditor::selectTrait(int id, int trait) {
  if (!hasTraitReference(id, trait)) {
    return false;
  }

  const int index = m_controller.indexOf(id);
  if (index < 0) {
    return false;
  }

  m_list->setSelectedRow(index);
  m_list->scrollToRow(index);
  return m_traits->selectEntry(trait);
}

void ActorEditor::refresh() {
  if (!m_ready) {
    return;
  }

  m_updating = true;
  m_list->clearRows();
  for (int index = 0; index < m_controller.count(); ++index) {
    m_list->addRow({m_controller.label(index)});
  }

  const int selected = m_controller.selection();
  if (selected >= 0) {
    m_list->setSelectedRow(selected);
    m_list->scrollToRow(selected);
  }

  m_updating = false;
  populate();
}

void ActorEditor::populate() {
  const int row = m_controller.row();
  m_form->widget("actorFields")->setVisible(row >= 0);
  m_form->widget("actorDetails")->setVisible(row >= 0);
  hidePopup();
  const bool reset = std::exchange(m_traitRow, row) != row;
  if (row < 0) {
    m_traits->setEntries(true, Json::array(), true);
    return;
  }

  syncFields(reset);
  m_updating = true;
  syncFaceIndex();
  m_traits->setEntries(true, m_controller.bindTraits(), reset);
  m_refreshGraphics = true;
  m_updating = false;
}

void ActorEditor::syncFields(bool reset) {
  m_updating = true;
  const auto& actor = m_controller.current();
  const auto syncText = [](auto* input, const std::string& text) {
    if (input->text() != text) {
      input->setText(text);
    }
  };

  syncText(m_name, actor.name);
  syncText(m_nickname, actor.nickname);
  if (reset) {
    for (auto* input : {m_profile, m_note}) {
      input->clearHistory();
      input->setCursorPosition(0);
    }
  }

  syncText(m_profile, actor.profile);
  syncText(m_note, actor.note);
  if (reset || !m_initial->hasPendingChange()) {
    m_initial->setRange(1, actor.maxLevel);
    m_initial->setValue(actor.initialLevel);
  }

  if (reset || !m_maximum->hasPendingChange()) {
    m_maximum->setRange(actor.initialLevel, 99);
    m_maximum->setValue(actor.maxLevel);
  }

  const int selected = m_class->currentIndex();
  if (!reset && selected >= 0 && std::cmp_less(selected, m_classes.size()) && m_classes.at(static_cast<std::size_t>(selected)) == actor.classId) {
    m_updating = false;
    return;
  }

  const auto index = std::ranges::find(m_classes, actor.classId) - m_classes.begin();
  if (index == std::ssize(m_classes)) {
    // A pasted actor can refer to a class absent from this project.
    m_classes.push_back(actor.classId);
    auto names = m_class->items();
    names.push_back(std::format("{:04}", actor.classId));
    m_class->setItems(std::move(names));
  }

  m_class->setCurrentIndex(static_cast<int>(index));
  m_updating = false;
}

bool ActorEditor::setMaximum(int count) {
  if (!m_ready || !m_controller.setMaximum(count)) {
    return false;
  }

  refresh();
  return true;
}

void ActorEditor::undo(bool redo) {
  if (m_controller.undo(redo)) {
    refresh();
  }
}

glacier::LineEdit* ActorEditor::propertyInput() const {
  return m_ready && isVisible() ? activeNumberEditor(std::array{m_initial, m_maximum, m_faceIndex}) : nullptr;
}

bool ActorEditor::hasPendingInput() const {
  return m_ready && isVisible() && m_controller.row() >= 0 && (m_initial->hasPendingChange() || m_maximum->hasPendingChange() || m_faceIndex->hasPendingChange());
}

void ActorEditor::commitInput() {
  if (!m_ready || !isVisible() || m_controller.row() < 0) {
    return;
  }

  for (auto* field : {m_initial, m_maximum, m_faceIndex}) {
    if (field->isFocused()) {
      field->handleEvent({.type = glacier::render::InputEventType::FocusLost});
    }
  }
}

bool ActorEditor::save() {
  commitInput();
  if (!m_controller.document().isModified()) {
    return true;
  }

  if (!m_controller.save()) {
    return false;
  }

  refreshMarkers();
  return true;
}

void ActorEditor::refreshMarkers() {
  for (int index = 0; index < m_controller.count(); ++index) {
    m_list->setCellText(index, 0, m_controller.label(index));
  }
}

void ActorEditor::discard() {
  m_controller.discard();
  m_traitRow = -1;
  refresh();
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

  if (m_controller.row() >= 0 && handleFormButton(*m_form, event, {m_face, m_character, m_battler})) {
    return true;
  }

  if (m_controller.row() >= 0 && m_traits->handle(renderer, event, cursor)) {
    return true;
  }

  if (m_controller.row() >= 0 && m_equipment->handleScrollBarEvent(event)) {
    return true;
  }

  if (m_controller.row() >= 0 && m_equipment->isFocused() && (event.type == KeyEnter || event.type == KeySpace)) {
    editEquipment(m_equipment->selectedRow());
    return true;
  }

  if (m_controller.row() >= 0 && m_list->isFocused() && (event.type == KeyCopy || event.type == KeyPaste || event.type == KeyCut)) {
    auto& clipboard = ::ClipboardManager::instance();
    constexpr auto kind = ::ClipboardManager::Kind::Actors;
    if (event.type == KeyPaste) {
      if (const auto actors = clipboard.get(kind); actors && m_controller.paste(*actors)) {
        refresh();
      }
    } else {
      const bool copied = clipboard.set(kind, m_controller.copy());
      if (event.type == KeyCut && copied && m_controller.clear()) {
        refresh();
      }
    }

    return true;
  }

  if (m_list->handleScrollBarEvent(event)) {
    return true;
  }

  if (event.type == MouseWheel && m_controller.row() >= 0 &&
      (m_initial->handleWheel(event.y, cursor) || m_maximum->handleWheel(event.y, cursor) || m_faceIndex->handleWheel(event.y, cursor) || m_equipment->handleWheel(event.y, cursor))) {
    return true;
  }

  if (event.type == MouseWheel && m_list->handleWheel(event.y, cursor)) {
    return true;
  }

  if (event.type == MouseMove) {
    m_list->handleMouseMove(cursor);
    if (m_controller.row() >= 0) {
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

    if (m_controller.row() < 0) {
      return false;
    }

    if (m_equipment->handleClick(cursor, event.clicks)) {
      if (event.clicks >= 2) {
        editEquipment(m_equipment->rowAt(cursor));
      }

      return true;
    }

    if (m_class->geometry().contains(cursor)) {
      m_class->showPopup(renderer);
      return true;
    }

    if (m_initial->handleClick(cursor) || m_maximum->handleClick(cursor) || m_faceIndex->handleClick(cursor)) {
      return true;
    }
  }

  if (m_controller.row() < 0) {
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
  m_list->setCellText(m_list->selectedRow(), 0, m_controller.label(m_controller.selection()));
}

void ActorEditor::paint(glacier::render::Renderer&, const glacier::Theme&) {
  // Hidden pages are populated during project loading. Wait until the
  // actor is on screen before requesting any images from the cache.
  if (!m_ready || m_controller.row() < 0 || !m_refreshGraphics) {
    return;
  }

  m_refreshGraphics = false;
  showImages();
  showEquipment();
}

void ActorEditor::syncFaceIndex() {
  const auto& actor = m_controller.current();
  const bool updating = std::exchange(m_updating, true);
  m_faceIndex->setEnabled(!actor.image(Graphic::Face).empty());
  m_faceIndex->setValue(actor.imageIndex(Graphic::Face) + 1);
  m_updating = updating;
}

void ActorEditor::showImages() {
  const auto& actor = m_controller.current();
  auto* resources = ResourceManager::instance();
  const auto face = actor.image(Graphic::Face);
  const int faceIndex = actor.imageIndex(Graphic::Face);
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
  const auto request = m_controller.beginImage(graphic);
  if (!request) {
    return;
  }

  if (graphic == Graphic::Character) {
    m_imagePicker.openCharacter(request->character());
  } else if (graphic == Graphic::Face) {
    m_imagePicker.openFace(request->name, request->index);
  } else {
    m_imagePicker.open("sv_actors", request->name);
  }

  if (!m_imagePicker.isOpen()) {
    m_controller.cancelImage();
  }
}

void ActorEditor::showEquipment() {
  const auto previous = m_equipment->selectedRow();
  m_equipment->clearRows();
  const auto& choices = m_traits->choices()->names();
  const auto types = choices.find("equipTypes");
  if (types == choices.end()) {
    return;
  }

  const auto& names = types->second;
  for (auto& slot : m_controller.equipmentSlots(static_cast<int>(names.size()) - 1)) {
    if (slot.id <= 0) {
      slot.name = glacier::tr("None");
    } else if (slot.name.empty()) {
      slot.name = std::format("#{}", slot.id);
    }

    m_equipment->addRow({names.at(static_cast<std::size_t>(slot.type)), slot.name});
  }

  if (previous >= 0 && previous < m_equipment->rowCount()) {
    m_equipment->setSelectedRow(previous);
  }
}

void ActorEditor::editEquipment(int slot) {
  if (auto choices = m_controller.beginEquipment(slot, m_equipment->rowCount())) {
    choices->items.emplace(0, glacier::tr("None"));
    m_equipmentPicker.open(glacier::tr("Select Equipment"), std::move(choices->items), choices->selected, false);
  }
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
