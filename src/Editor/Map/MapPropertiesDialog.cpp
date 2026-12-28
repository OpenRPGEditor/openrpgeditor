#include "Editor/Map/MapPropertiesDialog.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Database/JsonInteger.hpp"
#include "Database/TilesetDocument.hpp"
#include "Editor/App/ModifiedTitle.hpp"
#include "Editor/Database/MapDraftsPriv.hpp"
#include "Editor/Map/MapOperations.hpp"
#include "Editor/Picker/ObjectPicker.hpp"
#include "Editor/Project/Project.hpp"
#include "Editor/Widgets/EllipsisButton.hpp"
#include <array>
#include <cstddef>
#include <string_view>

#include "Editor/App/FormBindings.hpp"
#include "Editor/Map/MapEncounter.ui.hpp"
#include "Editor/Map/MapPropertiesDialog.ui.hpp"

namespace editor {
namespace {
constexpr std::array TOGGLES{"autoplayBgm", "autoplayBgs", "specifyBattleback", "disableDashing", "parallaxLoopX", "parallaxLoopY", "parallaxShow"};
constexpr std::array NUMBERS{"width", "height", "encounterStep", "parallaxSx", "parallaxSy"};
constexpr std::array REGIONS{"region0", "region1", "region2"};

const Json& field(const Json& data, std::string_view id) {
  static const Json empty;
  auto it = data.find(id);
  return it == data.end() ? empty : *it;
}

std::string text(const Json& data, std::string_view id) {
  const auto& value = field(data, id);
  return value.is_string() ? value.get<std::string>() : std::string{};
}

int integer(const Json& data, std::string_view id, int fallback = 0) {
  const auto& value = field(data, id);
  return rpgm::fitsInt(value) ? value.get<int>() : fallback;
}

ObjectPicker::Objects catalogue(const Project& project, std::string_view file, const Json* draft = nullptr) {
  ObjectPicker::Objects names;
  const auto source = draft == nullptr && project.documents != nullptr ? project.documents->open(rpgm::files::dataFile(project.data, file)) : nullptr;
  const auto* rows = source != nullptr ? &source->value() : draft;
  if (rows != nullptr && rows->is_array()) {
    int index = 0;
    for (const auto& item : *rows) {
      const int id = integer(item, "id", index++);
      if (item.is_object() && id > 0) {
        names.emplace(id, text(item, "name"));
      }
    }
  }

  return names;
}

std::string caption(const ObjectPicker::Objects& names, int id) {
  auto item = names.find(id);
  return std::format("{:04} {}", id, item != names.end() ? item->second : glacier::tr("Missing"));
}

template <class T>
T* control(glacier::JsonLayout* form, std::string_view id) {
  return dynamic_cast<T*>(form->widget(id));
}

class MapSeparator final : public glacier::Widget {
public:
  using glacier::Widget::Widget;

protected:
  void paint(glacier::render::Renderer& renderer, const glacier::Theme& theme) override {
    renderer.drawRectFilled(geometry(), theme.palette.border);
  }
};

bool loadForm(glacier::JsonLayout* form, bool encounter, glacier::DialogButtonBox::Buttons& buttons) {
  form->factory().registerType<EllipsisButton>("EllipsisButton", "Input", "PushButton");
  form->factory().registerType<MapSeparator>("MapSeparator", "Display", "Widget");
  FormBindings bindings(*form, encounter ? "MapEncounter" : "MapPropertiesDialog");
  if (!(encounter ? bindings.load<glacier::generated::MAP_ENCOUNTER>() : bindings.load<glacier::generated::MAP_PROPERTIES_DIALOG>())) {
    return false;
  }

  bindings.bind(buttons[0], "ok");
  bindings.bind(buttons[1], "cancel");
  if (!encounter) {
    bindings.bind(buttons[2], "apply");
  }

  return bindings.valid();
}
} // namespace

MapPropertiesDialog::MapPropertiesDialog()
: glacier::Dialog(glacier::tr("Map Properties"))
, m_encounter(glacier::tr("Encounter")) {
  setOpen(false);
  m_encounter.setOpen(false);
  m_ready = loadForms();
  if (!m_ready) {
    return;
  }

  bind();
  m_translation = glacier::translations().changed.connectScoped([this] {
    translate();
  });
}

bool MapPropertiesDialog::loadForms() {
  m_form = emplaceChild<glacier::JsonLayout>();
  m_encounterForm = m_encounter.emplaceChild<glacier::JsonLayout>();
  if (!loadForm(m_form, false, m_footer) || !loadForm(m_encounterForm, true, m_encounterFooter)) {
    return false;
  }

  m_table = control<glacier::TableView>(m_form, "encounterList");
  m_scroll = control<glacier::ComboBox>(m_form, "scrollType");
  m_note = control<glacier::ScriptEditor>(m_form, "note");
  for (auto id : TOGGLES) {
    if (!control<glacier::CheckBox>(m_form, id)) {
      return false;
    }
  }

  for (auto id : NUMBERS) {
    if (!control<glacier::SpinBox>(m_form, id)) {
      return false;
    }
  }

  for (auto id : {"name", "displayName"}) {
    if (!control<glacier::LineEdit>(m_form, id)) {
      return false;
    }
  }

  for (auto id : {"tilesetId", "bgm", "bgs", "battleback", "parallaxName", "add", "edit", "remove"}) {
    if (!control<glacier::PushButton>(m_form, id)) {
      return false;
    }
  }

  for (auto id : REGIONS) {
    if (!control<glacier::SpinBox>(m_encounterForm, id)) {
      return false;
    }
  }

  return m_table && m_scroll && m_note && control<glacier::PushButton>(m_encounterForm, "troopId") && control<glacier::SpinBox>(m_encounterForm, "weight") &&
         control<glacier::RadioButton>(m_encounterForm, "all") && control<glacier::RadioButton>(m_encounterForm, "regions");
}

void MapPropertiesDialog::bind() {
  m_footer[0]->clicked.connect([this] {
    commit(true);
  });

  m_footer[1]->clicked.connect([this] {
    reject();
  });

  m_footer[2]->clicked.connect([this] {
    commit(false);
  });

  m_encounterFooter[0]->clicked.connect([this] {
    commitEncounter();
  });

  m_encounterFooter[1]->clicked.connect([this] {
    m_encounter.reject();
  });

  control<glacier::LineEdit>(m_form, "name")->textChanged.connect([this](std::string_view value) {
    m_name = value;
  });

  control<glacier::LineEdit>(m_form, "displayName")->textChanged.connect([this](std::string_view value) {
    if (!m_loading) {
      m_map["displayName"] = value;
    }
  });

  m_note->setLineNumbersVisible(false);
  m_note->textChanged.connect([this](std::string_view value) {
    if (!m_loading) {
      m_map["note"] = value;
    }
  });

  for (auto id : TOGGLES) {
    control<glacier::CheckBox>(m_form, id)->toggled.connect([this, id](bool value) {
      if (m_loading) {
        return;
      }

      m_map[id] = value;
      updateControls();
    });
  }

  for (auto id : NUMBERS) {
    control<glacier::SpinBox>(m_form, id)->valueChanged.connect([this, id](int value) {
      if (!m_loading) {
        m_map[id] = value;
      }
    });
  }

  m_scroll->currentIndexChanged.connect([this](int value) {
    if (!m_loading && value >= 0) {
      m_map["scrollType"] = value;
    }
  });

  control<glacier::PushButton>(m_form, "tilesetId")->clicked.connect([this] {
    m_objects.open(glacier::tr("Tileset"), m_tilesets, integer(m_map, "tilesetId", 1), m_grouped);
  });

  control<glacier::PushButton>(m_encounterForm, "troopId")->clicked.connect([this] {
    m_objects.open(glacier::tr("Troop"), m_troops, m_troop, m_grouped);
  });

  m_objects.accepted.connect([this] {
    if (m_encounter.isOpen()) {
      m_troop = m_objects.selectedId();
      updateEncounter();
    } else {
      m_map["tilesetId"] = m_objects.selectedId();
      updateControls();
    }
  });

  for (auto id : {"bgm", "bgs"}) {
    control<glacier::PushButton>(m_form, id)->clicked.connect([this, id] {
      m_music = std::string_view(id) == "bgm";
      m_audio.open(m_music ? AudioCategory::Bgm : AudioCategory::Bgs, field(m_map, id));
    });
  }

  m_audio.accepted.connect([this] {
    auto& sound = m_map[m_music ? "bgm" : "bgs"];
    if (!sound.is_object()) {
      sound = Json::object();
    }

    sound.update(m_audio.audio());
    updateControls();
  });

  control<glacier::PushButton>(m_form, "battleback")->clicked.connect([this] {
    m_battleback = true;
    m_image.openPair("battlebacks1", "battlebacks2", text(m_map, "battleback1Name"), text(m_map, "battleback2Name"));
  });

  control<glacier::PushButton>(m_form, "parallaxName")->clicked.connect([this] {
    m_battleback = false;
    m_image.open("parallaxes", text(m_map, "parallaxName"));
  });

  m_image.accepted.connect([this] {
    if (m_battleback) {
      m_map["battleback1Name"] = m_image.selectedImage();
      m_map["battleback2Name"] = m_image.selectedImage2();
    } else {
      m_map["parallaxName"] = m_image.selectedImage();
    }

    updateControls();
  });

  m_table->setColumnsResizable(true);
  control<glacier::PushButton>(m_form, "add")->clicked.connect([this] {
    editEncounter(-1);
  });

  control<glacier::PushButton>(m_form, "edit")->clicked.connect([this] {
    editEncounter(m_table->selectedRow());
  });

  control<glacier::PushButton>(m_form, "remove")->clicked.connect([this] {
    removeEncounter();
  });

  m_table->dummyRowActivated.connect([this] {
    editEncounter(-1);
  });

  control<glacier::RadioButton>(m_encounterForm, "regions")->toggled.connect([this](bool active) {
    for (auto id : REGIONS) {
      m_encounterForm->widget(id)->setEnabled(active);
    }
  });
}

void MapPropertiesDialog::open(const Project& project, std::string name, const Json& data, MapDrafts drafts) {
  m_pointer = {};
  if (!m_ready || (!data.is_null() && !data.is_object())) {
    return;
  }

  m_loading = true;
  m_new = data.is_null();
  m_map = m_new ? MapOperations::create() : data;
  m_name = std::move(name);
  if (drafts.tilesets != nullptr) {
    m_tilesets.clear();
    for (const auto& tileset : drafts.tilesets->records()) {
      if (tileset.index > 0) {
        m_tilesets.emplace(tileset.index, tileset.name);
      }
    }
  } else {
    m_tilesets = catalogue(project, rpgm::files::TILESETS);
  }

  m_troops = catalogue(project, rpgm::files::TROOPS, drafts.troops);
  m_pendingPopup = false;
  m_objects.setOpen(false);
  m_audio.setOpen(false);
  m_image.setOpen(false);
  m_encounter.setOpen(false);
  m_form->handleEvent({.type = glacier::render::InputEventType::FocusLost});
  m_footer[2]->setVisible(!m_new);
  control<glacier::LineEdit>(m_form, "name")->setText(m_name);
  control<glacier::LineEdit>(m_form, "displayName")->setText(text(m_map, "displayName"));
  m_note->setText(text(m_map, "note"));
  for (auto id : TOGGLES) {
    control<glacier::CheckBox>(m_form, id)->setChecked(field(m_map, id) == true);
  }

  constexpr std::array defaults{17, 13, 30, 0, 0};
  for (size_t i = 0; i < NUMBERS.size(); ++i) {
    auto* spin = control<glacier::SpinBox>(m_form, NUMBERS[i]);
    const int value = integer(m_map, NUMBERS[i], defaults[i]);
    // Keep imported out-of-range values visible until the user changes them.
    spin->setRange(glacier::util::min(value, i < 3 ? 1 : -32), glacier::util::max(value, i < 2 ? 256 : i == 2 ? 999 : 32));
    spin->setValue(value);
  }

  translate();
  remember();
  m_loading = false;
  setOpen(true);
}

void MapPropertiesDialog::translate() {
  setTitle(m_new ? glacier::tr("New Map") : glacier::tr("Map Properties"));
  m_encounter.setTitle(glacier::tr("Encounter"));
  const bool loading = std::exchange(m_loading, true);
  m_scroll->setItems({glacier::tr("No Loop"), glacier::tr("Loop Vertically"), glacier::tr("Loop Horizontally"), glacier::tr("Loop Both")});
  m_scroll->setCurrentIndex(integer(m_map, "scrollType"));
  m_loading = loading;
  m_table->setHeaders({glacier::tr("Troop"), glacier::tr("Weight"), glacier::tr("Range")});
  m_table->setColumnWidth(1, 84);
  m_table->setColumnWidth(2, 118);
  m_table->setColumnAlignment(1, glacier::Alignment::Trailing);
  m_table->setDummyRow(glacier::TableView::DummyRowMode::DoubleClick, glacier::tr("Add Encounter"));
  refreshEncounters(loading ? -1 : m_table->selectedRow());
  updateControls();
  if (m_encounter.isOpen()) {
    updateEncounter();
  }
}

void MapPropertiesDialog::updateControls() {
  control<glacier::PushButton>(m_form, "tilesetId")->setText(caption(m_tilesets, integer(m_map, "tilesetId", 1)));
  control<glacier::PushButton>(m_form, "parallaxName")->setText(text(m_map, "parallaxName"));
  const auto reference = [this](const char* id, const char* toggle, std::string value) {
    auto* button = control<glacier::PushButton>(m_form, id);
    const bool enabled = field(m_map, toggle) == true;
    button->setEnabled(enabled);
    button->setText(enabled ? std::move(value) : std::string{});
  };

  reference("bgm", "autoplayBgm", text(field(m_map, "bgm"), "name"));
  reference("bgs", "autoplayBgs", text(field(m_map, "bgs"), "name"));
  auto battle = text(m_map, "battleback1Name");
  auto second = text(m_map, "battleback2Name");
  if (!battle.empty() && !second.empty()) {
    battle += " & ";
  }

  reference("battleback", "specifyBattleback", battle + second);
  for (auto id : {"parallaxSx", "scrollLabelX"}) {
    if (auto* widget = m_form->widget(id)) {
      widget->setEnabled(field(m_map, "parallaxLoopX") == true);
    }
  }

  for (auto id : {"parallaxSy", "scrollLabelY"}) {
    if (auto* widget = m_form->widget(id)) {
      widget->setEnabled(field(m_map, "parallaxLoopY") == true);
    }
  }
}

void MapPropertiesDialog::remember() {
  // Tile layers and events can be large. Only snapshot fields this form edits.
  m_original = Json::object();
  const auto save = [this](const char* id) {
    m_original[id] = field(m_map, id);
  };

  for (auto id : TOGGLES) {
    save(id);
  }

  for (auto id : NUMBERS) {
    save(id);
  }

  for (auto id : {"displayName", "note", "tilesetId", "scrollType", "bgm", "bgs", "battleback1Name", "battleback2Name", "parallaxName", "encounterList"}) {
    save(id);
  }

  m_originalName = m_name;
}

bool MapPropertiesDialog::modified() const {
  if (m_originalName != m_name) {
    return true;
  }

  for (const auto& [key, value] : m_original.items()) {
    if (value != field(m_map, key)) {
      return true;
    }
  }

  return false;
}

void MapPropertiesDialog::commit(bool close) {
  if (m_validator && !m_validator()) {
    return;
  }

  remember();
  if (close) {
    accept();
  } else {
    applied.emit();
  }
}

void MapPropertiesDialog::refreshEncounters(int selection) {
  m_table->clearRows();
  const auto& entries = field(m_map, "encounterList");
  if (entries.is_array()) {
    for (const auto& entry : entries) {
      std::string range;
      const auto& ids = field(entry, "regionSet");
      if (ids.is_array()) {
        for (const auto& id : ids) {
          if (id.is_number_integer()) {
            if (!range.empty()) {
              range += ", ";
            }

            range += id.dump();
          }
        }
      }

      const auto& weight = field(entry, "weight");
      m_table->addRow({caption(m_troops, integer(entry, "troopId")), weight.is_number_integer() ? weight.dump() : "0", range.empty() ? glacier::tr("Entire Map") : range});
    }
  }

  m_table->setSelectedRow(glacier::util::min(selection, m_table->rowCount() - 1));
  m_form->widget("add")->setEnabled(entries.is_null() || entries.is_array());
}

void MapPropertiesDialog::selectReference(int encounter) {
  if (encounter < 0) {
    m_form->widget("tilesetId")->setFocused(true);
  } else if (encounter < m_table->rowCount()) {
    m_table->setSelectedRow(encounter);
    m_table->scrollToRow(encounter);
    m_table->setFocused(true);
  }
}

void MapPropertiesDialog::removeEncounter() {
  const int row = m_table->selectedRow();
  if (row < 0 || row >= m_table->rowCount()) {
    return;
  }

  auto& entries = m_map["encounterList"];
  entries.erase(entries.begin() + row);
  refreshEncounters(row);
}

void MapPropertiesDialog::editEncounter(int row) {
  if (row >= m_table->rowCount() || !m_form->widget("add")->isEnabled()) {
    return;
  }

  if (!m_encounterController.begin(field(m_map, "encounterList"), row, m_troops.empty() ? 1 : m_troops.begin()->first)) {
    return;
  }

  const auto& entry = m_encounterController.entry();
  m_encounterForm->handleEvent({.type = glacier::render::InputEventType::FocusLost});
  m_troop = entry.troopId();
  auto* weight = control<glacier::SpinBox>(m_encounterForm, "weight");
  const int value = entry.weight();
  weight->setRange(glacier::util::min(1, value), glacier::util::max(100, value));
  weight->setValue(value);
  const bool limited = m_encounterController.restricted();
  control<glacier::RadioButton>(m_encounterForm, limited ? "regions" : "all")->setChecked(true);
  for (std::size_t index = 0; index < REGIONS.size(); ++index) {
    auto* region = control<glacier::SpinBox>(m_encounterForm, REGIONS.at(index));
    region->setRange(0, 255);
    region->setValue(m_encounterController.regions().at(index));
    region->setEnabled(limited);
  }

  m_encounter.setOpen(true);
  updateEncounter();
}

MapEncounterController::Regions MapPropertiesDialog::encounterRegions() const {
  MapEncounterController::Regions values{};
  static_assert(REGIONS.size() == values.size());
  for (std::size_t index = 0; index < REGIONS.size(); ++index) {
    values.at(index) = control<glacier::SpinBox>(m_encounterForm, REGIONS.at(index))->value();
  }

  return values;
}

void MapPropertiesDialog::updateEncounter() {
  control<glacier::PushButton>(m_encounterForm, "troopId")->setText(caption(m_troops, m_troop));
  const int weight = control<glacier::SpinBox>(m_encounterForm, "weight")->value();
  const bool limited = control<glacier::RadioButton>(m_encounterForm, "regions")->isChecked();
  const auto values = encounterRegions();
  m_encounterFooter.at(0)->setEnabled(m_encounterController.valid(m_troop, limited, values));
  setModifiedTitle(m_encounter, m_encounterController.modified(m_troop, weight, limited, values));
}

void MapPropertiesDialog::commitEncounter() {
  const int weight = control<glacier::SpinBox>(m_encounterForm, "weight")->value();
  const bool limited = control<glacier::RadioButton>(m_encounterForm, "regions")->isChecked();
  const auto values = encounterRegions();
  if (!m_encounterController.valid(m_troop, limited, values)) {
    return;
  }

  if (!m_map.contains("encounterList")) {
    m_map.emplace("encounterList", Json::array());
  }

  const int row = m_encounterController.commit(m_map.at("encounterList"), m_troop, weight, limited, values);
  m_encounter.accept();
  refreshEncounters(row);
}

glacier::Dialog* MapPropertiesDialog::activeDialog() {
  for (auto* dialog : std::array<glacier::Dialog*, 4>{&m_objects, &m_image, &m_audio, &m_encounter}) {
    if (dialog->isOpen()) {
      return dialog;
    }
  }

  return nullptr;
}

void MapPropertiesDialog::layout(glacier::Rect area) {
  if (!isOpen() || !m_ready) {
    return;
  }

  layoutIn(area, {888, 638});
  const auto place = [this](glacier::Dialog& dialog, glacier::JsonLayout* form, glacier::DialogButtonBox::Buttons footer) {
    const auto bounds = dialog.geometry();
    form->setGeometry(bounds);
    m_box.layout({bounds.x + 10, bounds.bottom() - 44, bounds.width - 20, 40}, footer);
  };

  place(*this, m_form, m_footer);
  if (m_encounter.isOpen()) {
    m_encounter.layoutIn(area, {390, 308});
    place(m_encounter, m_encounterForm, m_encounterFooter);
    updateEncounter();
  }

  bool selected = m_table->selectedRow() >= 0;
  m_form->widget("edit")->setEnabled(selected);
  m_form->widget("remove")->setEnabled(selected);
  bool dirty = modified();
  m_footer[2]->setEnabled(dirty);
  setModifiedTitle(*this, dirty);
}

void MapPropertiesDialog::handle(glacier::render::Renderer&, const glacier::render::InputEvent& event, glacier::Rect area) {
  if (!isOpen() || !m_ready) {
    return;
  }

  using enum glacier::render::InputEventType;
  if (m_objects.handle(event) || m_image.handle(event)) {
    m_pointer = {};
    return;
  }

  if (m_audio.isOpen()) {
    m_pointer = {};
    m_audio.handle(event, area);
    return;
  }

  if (m_encounter.isOpen()) {
    m_pointer = {};
    if (m_encounter.handleMove(event, area)) {
      return;
    }

    if (m_encounterForm->handleEvent(event)) {
      return;
    }

    if (event.type == KeyEscape) {
      m_encounter.reject();
    } else if (event.type == KeyEnter) {
      commitEncounter();
    }

    return;
  }

  if (m_scroll->isPopupVisible()) {
    m_scroll->handlePopupEvent(event);
    return;
  }

  if (handleMove(event, area)) {
    m_pointer = {};
    return;
  }

  const glacier::Vec2 point{event.x, event.y};
  if ((event.type == MouseDown && event.button == 1 && m_scroll->geometry().contains(point)) || (m_scroll->isFocused() && (event.type == KeyEnter || event.type == KeySpace))) {
    glacier::FocusChain(*m_form).handleEvent(event);
    m_pendingPopup = true;
    return;
  }

  m_pointer.update(event);

  if (event.type == MouseWheel && m_table->geometry().contains(m_pointer.position)) {
    m_table->handleWheel(event.y, m_pointer.position);
    return;
  }

  if (m_table->handleScrollBarEvent(event)) {
    return;
  }

  if (event.type == MouseMove) {
    m_table->handleMouseMove(point);
  }

  if (event.type == MouseDown && event.button == 1 && m_table->geometry().contains(point)) {
    glacier::FocusChain(*m_form).handleEvent(event);
    const int row = m_table->rowAt(point);
    m_table->handleClick(point, event.clicks);
    if (event.clicks >= 2 && row >= 0 && row < m_table->rowCount()) {
      editEncounter(row);
    }

    return;
  }

  if (m_table->isFocused()) {
    if (event.type == KeyDelete) {
      removeEncounter();
      return;
    }

    if (event.type == KeyEnter) {
      editEncounter(m_table->selectedRow());
      return;
    }
  }

  if (event.type == MouseDown && m_note->geometry().contains(point)) {
    glacier::FocusChain(*m_form).handleEvent(event);
  }

  if (m_note->isFocused() && event.type != KeyTab && (event.type != MouseWheel || m_note->geometry().contains(m_pointer.position)) && m_note->handleEvent(event)) {
    return;
  }

  if (m_form->handleEvent(event)) {
    return;
  }

  if (event.type == KeyEscape) {
    reject();
  } else if (event.type == KeyEnter) {
    commit(true);
  }
}

void MapPropertiesDialog::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isOpen() || !m_ready) {
    return;
  }

  auto dim = [&] {
    renderer.drawRectFilled(renderer.currentClipRect(), glacier::Color::fromHex(0, .38f));
  };

  dim();
  glacier::Dialog::render(renderer, theme);
  if (m_encounter.isOpen()) {
    dim();
    m_encounter.render(renderer, theme);
  }

  m_objects.render(renderer, theme);
  m_image.render(renderer, theme);
  m_audio.render(renderer, theme);
  if (std::exchange(m_pendingPopup, false)) {
    m_scroll->showPopup(renderer);
  }

  m_scroll->pollPopupEvents();
  m_scroll->renderPopup(renderer, theme);
}
} // namespace editor
