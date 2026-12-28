#include "Editor/Widgets/WindowSkinPriv.hpp"
#include "glacier/widgets/buttons/RadioButton.hpp"
#include "glacier/widgets/containers/GroupBox.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include "glacier/widgets/views/TableView.hpp"
#if !ORE_COMPILE_LAYOUTS
#include "glacier/core/Resource.hpp"
#endif

#include "Database/Globals.hpp"
#include "Editor/App/Translation.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/NumberEditorPriv.hpp"
#include "Editor/Database/StartMaps.hpp"
#include "Editor/Database/SystemController.hpp"
#include "Editor/Database/SystemRecords.hpp"
#include "Editor/Picker/AudioPicker.hpp"
#include "Editor/Picker/ImagePicker.hpp"
#include "Editor/Picker/ObjectPicker.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "Editor/Widgets/CheckerboardButton.hpp"
#include "Editor/Widgets/EllipsisButton.hpp"
#include "glacier/core/Image.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/layout/GridLayout.hpp"
#include "glacier/layout/SizePolicy.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/util/Math.hpp"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#if ORE_COMPILE_LAYOUTS
#include "Editor/Database/SystemRecord.ui.hpp"
#include "Editor/Database/TermsRecord.ui.hpp"
#include "Editor/Database/TypesRecord.ui.hpp"
#endif
#if ORE_LIVE_LAYOUTS
#include "Editor/App/LiveLayouts.hpp"
#endif
#include <algorithm>
#include <array>
#include <cctype>
#include <format>
#include <limits>
#include <magic_enum/magic_enum.hpp>
#include <map>
#include <set>
#include <utility>

namespace editor {
namespace {
using Json = DatabasePages::Json;
using Path = Json::json_pointer;
using MotionField = SystemController::MotionField;
using BattleMode = SystemController::BattleMode;
constexpr std::array BATTLE_MODES{std::pair{"turnBased", BattleMode::TurnBased}, std::pair{"activeTpb", BattleMode::Active}, std::pair{"waitTpb", BattleMode::Wait}};
constexpr std::array START_BUTTONS{"playerStart", "boatStart", "shipStart", "airshipStart"};
using TypeList = SystemController::TypeList;
constexpr std::array TERM_SECTIONS{"basic", "params", "commands", "messages"};
constexpr std::array SYSTEM_SECTIONS{"general", "settings"};

std::string caption(std::string_view key) {
  std::string name;
  for (unsigned char c : key) {
    if (!name.empty() && std::isupper(c)) {
      name += ' ';
    }

    name += name.empty() ? char(std::toupper(c)) : char(c);
  }

  return glacier::tr(name);
}

std::string display(const Json& value) {
  if (value.is_string()) {
    return value.get<std::string>();
  }

  if (value.is_boolean()) {
    return value.get<bool>() ? glacier::tr("Yes") : glacier::tr("No");
  }

  return value.dump(-1, ' ', false, Json::error_handler_t::replace);
}

bool visible(const glacier::Widget* widget) {
  for (auto* current = widget; current; current = current->parentWidget()) {
    if (!current->isVisible()) {
      return false;
    }
  }

  return true;
}
} // namespace

struct SystemRecords::Impl {
  SystemRecords& owner;
  SystemController controller;
  std::unique_ptr<ImagePicker> vehiclePicker;
  std::unique_ptr<AudioPicker> audioPicker;
  std::unique_ptr<ObjectPicker> objectPicker;
  std::vector<std::size_t> motionSlots;
  std::vector<SystemController::MotionRow> motions;
  enum class Choice : std::uint8_t {
    Start,
    Motion,
    Member,
  };

  Choice pickerMode{};
  std::vector<Path> unavailableMembers;
  StartMaps maps;
  bool grouped{};
  glacier::Image windowSheet;
  std::optional<SystemController::Tone> previewTone;
  bool previewMZ{};
  glacier::JsonLayout* form{};
  glacier::TabWidget* tabs{};
  int category{-1};
  int section{};
  std::map<glacier::TableView*, std::vector<Path>> rows;
  std::vector<glacier::Widget*> fields;
  std::vector<glacier::SpinBox*> numbers;
  Path selected;
  std::optional<std::string> initialText;
  std::array<int, SystemController::AUDIO_KEYS.size()> initialMixer{};
  std::string pendingType;
  int pendingMaximum{};
  bool updating{};
  bool mzColumns{};
  std::string query;
  bool byName{};
  glacier::Vec2 pointer{};
  glacier::ScopedConnection translation;

  Impl(SystemRecords& view, DatabasePages& data, SystemController::ActorNames actors)
  : owner(view)
  , controller(data, std::move(actors))
  , form(view.emplaceChild<glacier::JsonLayout>()) {
    form->factory().registerNative<CheckerboardButton>();
    form->factory().registerNative<EllipsisButton>();
    translation = glacier::translations().changed.connectScoped([this] {
      refresh();
    });
  }

  template <class T>
  T* get(std::string_view id) const {
    return dynamic_cast<T*>(form->widget(id));
  }

  const Json* find(const Path& path) const {
    return controller.find(path);
  }

  bool matches(std::string_view name, std::string_view value) const {
    const auto equal = [](unsigned char a, unsigned char b) {
      return std::tolower(a) == std::tolower(b);
    };

    return query.empty() || std::ranges::contains_subrange(name, query, equal) || (!byName && std::ranges::contains_subrange(value, query, equal));
  }

  bool load() {
    const int index = controller.category() - SystemController::SYSTEM;
    if (index < 0 || index > 2) {
      return false;
    }

    glacier::DiagnosticBag diagnostics;
    [[maybe_unused]] constexpr std::array names{"SystemRecord", "TypesRecord", "TermsRecord"};
#if ORE_COMPILE_LAYOUTS
    const std::array definitions{&glacier::generated::SYSTEM_RECORD, &glacier::generated::TYPES_RECORD, &glacier::generated::TERMS_RECORD};
    if (!form->load(*definitions[index], diagnostics)) {
      return false;
    }
#else
    const auto bytes = glacier::Resource::read(std::format(":/assets/layouts/{}.json", names.at(index)));
    if (!bytes || !form->load(std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), diagnostics)) {
      return false;
    }
#endif
#if ORE_LIVE_LAYOUTS
    LiveLayouts::track(*form, names[index]);
#endif
    category = controller.category();
    selected = Path{};
    rows.clear();
    fields.clear();
    numbers.clear();
    mzColumns = false;
    tabs = get<glacier::TabWidget>("sections");
    if (tabs) {
      for (int i = 0; i < (category == SystemController::SYSTEM ? 2 : 4); ++i) {
        tabs->addTab("");
      }

      tabs->currentChanged.connect([this](int) {
        if (updating) {
          return;
        }

        if (!owner.hasPendingProperty()) {
          showSection();
        } else if (!apply()) {
          updating = true;
          tabs->setCurrentIndex(section);
          updating = false;
        }
      });
    }

    if (category == SystemController::TYPES) {
      for (const auto* key : TypeList::KEYS) {
        bindType(key);
      }
    } else {
      bindFields(*form->rootWidget());
      if (category == SystemController::SYSTEM) {
        for (const auto* key : SystemController::AUDIO_KEYS) {
          numbers.push_back(get<glacier::SpinBox>(key));
        }

        for (const auto* id : {"titleGrid", "startGrid"}) {
          auto* grid = dynamic_cast<glacier::GridLayout*>(form->widget(id)->layout());
          if (grid == nullptr) {
            return false;
          }

          grid->setColumnStretch(0, 0);
        }

        for (const auto* id : {"boatImageLabel", "shipImageLabel", "airshipImageLabel"}) {
          auto* label = form->widget(id);
          if (label == nullptr) {
            return false;
          }

          auto policy = label->sizePolicy();
          policy.setHorizontalPolicy(glacier::SizePolicy::Minimum);
          label->setSizePolicy(policy);
        }

        for (const auto& [id, mode] : BATTLE_MODES) {
          auto* button = get<glacier::RadioButton>(id);
          auto policy = button->sizePolicy();
          policy.setHorizontalPolicy(glacier::SizePolicy::Minimum);
          button->setSizePolicy(policy);
          button->toggled.connect([this, mode](bool checked) {
            if (checked && !updating && commitBeforeRadioChange()) {
              controller.setBattleMode(mode);
              refresh();
            }
          });
        }

        bindSizes();
        for (const auto* id : {"menus", "categories"}) {
          auto* group = get<glacier::GroupBox>(id);
          if (group == nullptr) {
            return false;
          }

          // Shared checkbox widths must not take space from the other settings panels.
          auto policy = group->sizePolicy();
          policy.setHorizontalPolicy(glacier::SizePolicy::Ignored);
          group->setSizePolicy(policy);
        }

        get<glacier::PushButton>("apply")->clicked.connect([this] {
          apply();
        });

        auto* party = get<glacier::TableView>("partyMembers");
        constexpr int lastStartingMember = 3;
        party->setMinimumSize({.height = party->rowRect(lastStartingMember).bottom() - party->geometry().y});

        const auto addMember = [this] {
          if (owner.commitProperty()) {
            chooseMember(true);
          }
        };

        for (const auto* id : {"partyMembers", "magicSkills"}) {
          get<glacier::TableView>(id)->dummyRowActivated.connect(addMember);
        }

        get<glacier::PushButton>("add")->clicked.connect(addMember);

        get<glacier::PushButton>("remove")->clicked.connect([this] {
          removeMember();
        });

        for (std::size_t slot = 0; slot < SystemController::VEHICLES.size(); ++slot) {
          auto* button = vehicleButton(slot);
          if (button == nullptr) {
            return false;
          }

          button->setSizePolicy(glacier::SizePolicy::ignored());
          button->clicked.connect([this, slot] {
            chooseVehicle(slot);
          });
        }

        for (std::size_t slot = 0; slot < START_BUTTONS.size(); ++slot) {
          auto* button = get<EllipsisButton>(START_BUTTONS.at(slot));
          if (button == nullptr) {
            return false;
          }

          button->setSizePolicy(glacier::SizePolicy::ignored());
          button->clicked.connect([this, slot] {
            chooseStart(slot);
          });
        }

        for (const auto field : {MotionField::Type, MotionField::Image}) {
          auto* button = motionButton(field);
          if (button == nullptr) {
            return false;
          }

          button->setSizePolicy(glacier::SizePolicy::ignored());
          button->clicked.connect([this, field] {
            chooseMotion(field);
          });
        }

        auto* color = get<CheckerboardButton>("windowColor");
        if (color == nullptr) {
          return false;
        }

        color->setSizePolicy(glacier::SizePolicy::ignored());
        color->clicked.connect([this] {
          if (!owner.commitProperty()) {
            return;
          }

          if (auto tone = controller.requestTone()) {
            owner.toneRequested.emit(*tone);
          }
        });

        get<glacier::PushButton>("titleImages")->clicked.connect([this] {
          chooseImages(true);
        });

        get<glacier::PushButton>("battleImages")->clicked.connect([this] {
          chooseImages(false);
        });
      } else {
        auto* messages = get<glacier::TableView>("messageList");
        messages->setFirstColumnWidth(180);
        get<glacier::LineEdit>("messageText")->textChanged.connect([this, messages](std::string_view text) {
          if (updating || selected.empty()) {
            return;
          }

          if (!controller.setMessage(selected, text)) {
            refresh();
            return;
          }

          messages->setCellText(messages->selectedRow(), 1, std::string(text));
        });
      }
    }

    return true;
  }

  void bindFields(glacier::Widget& parent) {
    for (auto& child : parent.children()) {
      auto* widget = dynamic_cast<glacier::Widget*>(child.get());
      if (!widget) {
        continue;
      }

      const auto id = std::string(widget->objectName());
      if (auto* table = dynamic_cast<glacier::TableView*>(widget)) {
        rows[table] = {};
        table->setColumnsResizable(true);
        table->rowSelected.connect([this, table](int row) {
          if (updating || row < 0) {
            return;
          }

          if (!owner.hasPendingProperty()) {
            select(*table, row);
            return;
          }

          // Applying rebuilds filtered rows. Follow the destination by path.
          const auto& paths = rows.at(table);
          if (std::cmp_less(row, paths.size()) && !apply(paths.at(static_cast<std::size_t>(row))) && owner.hasPendingProperty()) {
            updating = true;
            const auto previous = std::ranges::find(paths, selected);
            table->setSelectedRow(previous == paths.end() ? -1 : static_cast<int>(previous - paths.begin()));
            updating = false;
          }
        });
      } else if (auto* check = dynamic_cast<glacier::CheckBox*>(widget)) {
        fields.push_back(widget);
        check->toggled.connect([this, path = "/" + id](bool on) {
          if (!updating && !controller.setFlag(path, on)) {
            refresh();
          }
        });
      } else if (auto* edit = dynamic_cast<glacier::LineEdit*>(widget)) {
        if (id == "value" || id == "messageText") {
          continue;
        }

        fields.push_back(widget);
        edit->textChanged.connect([this, path = "/" + id](std::string_view text) {
          if (!updating && !controller.setFieldText(path, text)) {
            refresh();
          }
        });
      } else if (widget->layout()) {
        bindFields(*widget);
      }
    }
  }

  void cancelResize() {
    if (pendingType.empty()) {
      return;
    }

    auto* button = get<glacier::PushButton>(pendingType + "Resize");
    button->setText(glacier::tr("Set Maximum"));
    button->setToolTip({});
    pendingType.clear();
  }

  void bindType(std::string key) {
    auto* table = get<glacier::TableView>(key);
    rows[table] = {};
    table->setHeaders({glacier::tr("Name")});
    table->setHeaderVisible(false);
    auto* input = get<glacier::LineEdit>(key + "Name");
    auto* maximum = get<glacier::SpinBox>(key + "Max");
    numbers.push_back(maximum);
    table->rowSelected.connect([this, table, input](int row) {
      if (!updating) {
        showType(*table, *input, row);
      }
    });

    input->textChanged.connect([this, table](std::string_view text) {
      const int row = table->selectedRow();
      if (updating || row < 0 || std::cmp_greater_equal(row, rows.at(table).size())) {
        return;
      }

      cancelResize();
      const auto& path = rows.at(table).at(static_cast<std::size_t>(row));
      if (!controller.setTypeName(path, text)) {
        refresh();
        return;
      }

      table->setCellText(row, 0, std::format("{:0>2}  {}", path.back(), text));
    });

    maximum->valueChanged.connect([this](int) {
      if (!updating) {
        cancelResize();
      }
    });

    auto* button = get<glacier::PushButton>(key + "Resize");
    button->clicked.connect([this, key, maximum, button] {
      const int limit = maximum->value();
      const bool confirmed = pendingType == key && pendingMaximum == limit;
      cancelResize();
      if (controller.resizeType(key, limit, confirmed) == SystemController::ResizeResult::Confirm) {
        pendingType = key;
        pendingMaximum = limit;
        button->setText(glacier::tr("Confirm removal"));
        button->setToolTip(glacier::trFormat("Entries after {} will be removed. Click again to confirm or press Escape to cancel.", limit));
        return;
      }

      refresh();
    });
  }

  void showType(glacier::TableView& table, glacier::LineEdit& input, int row) {
    const auto& paths = rows.at(&table);
    const auto* name = row >= 0 && std::cmp_less(row, paths.size()) ? controller.typeName(paths.at(static_cast<std::size_t>(row))) : nullptr;
    input.setEnabled(name != nullptr);
    const bool loading = std::exchange(updating, true);
    input.setText(name != nullptr ? *name : "");
    updating = loading;
  }

  void types() {
    for (const std::string key : TypeList::KEYS) {
      auto* table = get<glacier::TableView>(key);
      auto& paths = rows.at(table);
      const auto row = table->selectedRow();
      const auto old = row >= 0 && std::cmp_less(row, paths.size()) ? paths.at(static_cast<std::size_t>(row)) : Path{};
      table->clearRows();
      paths.clear();
      const auto list = controller.types(key);
      int selectedRow = 0;
      for (std::size_t id = 1; id <= list.maximum(); ++id) {
        const auto* value = list.name(id);
        const std::string_view name = value != nullptr ? std::string_view(*value) : std::string_view{};
        if (!matches(name, std::to_string(id))) {
          continue;
        }

        paths.push_back(Path{} / key / id);
        if (paths.back() == old) {
          selectedRow = table->rowCount();
        }

        table->addRow({std::format("{:02}  {}", id, name)});
      }

      auto* maximum = get<glacier::SpinBox>(key + "Max");
      maximum->setEnabled(list.available());
      maximum->setRange(list.minimum(), std::numeric_limits<int>::max());
      maximum->setValue(static_cast<int>(list.maximum()));
      get<glacier::PushButton>(key + "Resize")->setEnabled(list.available());
      table->setSelectedRow(paths.empty() ? -1 : selectedRow);
      showType(*table, *get<glacier::LineEdit>(key + "Name"), table->selectedRow());
    }
  }

  void append(glacier::TableView& table, const Path& path, const Json& value, std::string name) {
    // Each audio cue is one row. Select it to edit its mixer controls as a unit.
    if ((table.objectName() == "music" || table.objectName() == "sounds") && value.is_object() && value.contains("name") && value["name"].is_string()) {
      append(table, path / "name", value["name"], std::move(name));
      return;
    }

    if (value.is_structured()) {
      size_t index = 0;
      for (const auto& [key, item] : value.items()) {
        std::string part = caption(key);
        if (value.is_array()) {
          part = std::format("{}", index + 1);
          if (table.objectName() == "sounds" && index < magic_enum::enum_count<SoundType>()) {
            part = DecodeEnumName(magic_enum::enum_value<SoundType>(index));
          }
        }

        append(table, path / key, item, name.empty() ? part : std::format("{} · {}", name, part));
        ++index;
      }

      return;
    }

    if (value.is_null()) {
      return;
    }

    const auto text = display(value);
    if (!matches(name, text)) {
      return;
    }

    rows[&table].push_back(path);
    table.addRow({std::move(name), text});
  }

  [[nodiscard]] CheckerboardButton* vehicleButton(std::size_t slot) const {
    return get<CheckerboardButton>(std::string(SystemController::VEHICLES.at(slot)) + "Image");
  }

  [[nodiscard]] bool handledStart(std::string_view key, std::string_view field) const {
    if (!maps.dimensions || !maps.names || !query.empty() || (field != "startMapId" && field != "startX" && field != "startY")) {
      return false;
    }

    if (key.empty()) {
      return controller.start(0).has_value();
    }

    for (std::size_t slot = 0; slot < SystemController::VEHICLES.size(); ++slot) {
      if (SystemController::VEHICLES.at(slot) == key) {
        return controller.start(slot + 1).has_value();
      }
    }

    return false;
  }

  [[nodiscard]] bool vehicleImageAvailable(const std::string& key) const {
    for (std::size_t slot = 0; slot < SystemController::VEHICLES.size(); ++slot) {
      if (SystemController::VEHICLES.at(slot) == key) {
        return controller.vehicleImage(slot).has_value();
      }
    }

    return false;
  }

  void showVehicles() const {
    for (std::size_t slot = 0; slot < SystemController::VEHICLES.size(); ++slot) {
      auto* button = vehicleButton(slot);
      const auto image = controller.vehicleImage(slot);
      button->setEnabled(image.has_value());
      if (!image || image->name.empty()) {
        button->setImage({});
        button->setToolTip(image ? glacier::tr("(None)") : glacier::tr("Unavailable"));
        continue;
      }

      const bool single = ResourceManager::characterPrefix(image->name).contains('$');
      const int index = single ? 0 : image->index;
      const float columns = single ? 3.F : 12.F;
      const float sheetRows = single ? 4.F : 8.F;
      const int top = (index / 4) * 4;
      const glacier::Rect standing{.x = static_cast<float>(((index % 4) * 3) + 1) / columns, .y = static_cast<float>(top) / sheetRows, .width = 1.F / columns, .height = 1.F / sheetRows};
      const auto sheet =
          ResourceManager::validSheetName(image->name) ? ResourceManager::instance()->loadCharacterImage(image->name).withFilter(glacier::render::TextureFilter::Nearest) : glacier::Image{};
      button->setImage(sheet, standing, std::numeric_limits<float>::max());
      button->setToolTip(sheet.isNull() ? glacier::trFormat("Missing image: {}", image->name) : glacier::trFormat("{} · Character {}", image->name, index + 1));
    }
  }

  void showStarts() const {
    const auto names = maps.names ? maps.names() : ObjectPicker::Objects{};
    for (std::size_t slot = 0; slot < START_BUTTONS.size(); ++slot) {
      auto* button = get<EllipsisButton>(START_BUTTONS.at(slot));
      const auto position = controller.start(slot);
      button->setEnabled(position && maps.names && maps.dimensions);
      auto label = position ? glacier::tr("None") : glacier::tr("Unavailable");
      if (position && position->mapId > 0) {
        const auto found = names.find(position->mapId);
        const auto name = found == names.end() || found->second.empty() ? glacier::trFormat("Map {}", position->mapId) : found->second;
        label = std::format("{} ({}, {})", name, position->x, position->y);
      }

      button->setText(label);
      button->setToolTip(label);
    }
  }

  [[nodiscard]] ObjectPicker& objects(Choice purpose) {
    pickerMode = purpose;
    if (!objectPicker) {
      objectPicker = std::make_unique<ObjectPicker>();
      objectPicker->accepted.connect([this] {
        const int id = objectPicker->selectedId();
        const bool applied = pickerMode == Choice::Member ? controller.acceptMember(id, selected) : pickerMode != Choice::Motion || controller.acceptMotion(id);
        refresh();
        if (!applied && category == SystemController::SYSTEM) {
          get<glacier::Label>("selection")->setText(pickerMode == Choice::Member ? glacier::tr("Selection unchanged") : glacier::tr("Motion unchanged"));
        }
      });
    }

    objectPicker->setLayoutDirection(owner.layoutDirection());
    return *objectPicker;
  }

  [[nodiscard]] EllipsisButton* motionButton(MotionField field) const {
    return get<EllipsisButton>(field == MotionField::Image ? "motionImage" : "motionType");
  }

  void bindSizes() {
    for (const auto& group : SystemController::SIZES) {
      for (const int size : group.choices) {
        auto* button = get<glacier::RadioButton>(std::format("{}{}", group.key, size));
        button->toggled.connect([this, key = group.key, size](bool checked) {
          if (checked && !updating && commitBeforeRadioChange()) {
            controller.setAssetSize(key, size);
            refresh();
          }
        });
      }
    }
  }

  bool commitBeforeRadioChange() {
    if (owner.commitProperty()) {
      return true;
    }

    // The toggle has already changed. Restore it without replacing the invalid field.
    updating = true;
    showRadioChoices(controller.battleMode());
    updating = false;
    return false;
  }

  void showRadioChoices(std::optional<BattleMode> battleMode) const {
    form->widget("battleModes")->setVisible(battleMode.has_value());
    for (const auto& [id, mode] : BATTLE_MODES) {
      get<glacier::RadioButton>(id)->setChecked(battleMode == mode);
    }

    form->widget("sizes")->setVisible(controller.isMZ());
    for (const auto& group : SystemController::SIZES) {
      const auto current = controller.assetSize(group.key);
      for (const int size : group.choices) {
        auto* button = get<glacier::RadioButton>(std::format("{}{}", group.key, size));
        button->setEnabled(current.has_value());
        button->setChecked(current == size);
      }
    }
  }

  void showMotions() {
    auto* table = get<glacier::TableView>("attackMotions");
    table->setHeaders({glacier::tr("Type"), glacier::tr("Motion"), glacier::tr("Image")});
    table->setToolTip(glacier::tr("Double-click a motion or image to edit it. Press Enter to choose a motion."));
    motionSlots.clear();
    motions = controller.motionRows();
    const auto types = controller.motionChoices(MotionField::Type);
    const auto images = controller.motionChoices(MotionField::Image);
    const auto label = [](const ObjectPicker::Objects& names, std::optional<int> id) {
      if (!id) {
        return glacier::tr("Unavailable");
      }

      const auto found = names.find(*id);
      return found == names.end() ? glacier::trFormat("ID {}", *id) : found->second;
    };

    auto& paths = rows.at(table);
    for (std::size_t index = 0; index < motions.size(); ++index) {
      const auto& entry = motions.at(index);
      const auto type = label(types, entry.type);
      const auto image = label(images, entry.image);
      if (matches(entry.weapon, type) || matches(entry.weapon, image)) {
        motionSlots.push_back(index);
        paths.push_back(Path("/attackMotions") / index);
        table->addRow({entry.weapon, type, image});
      }
    }
  }

  void showMotionControls(bool show) const {
    form->widget("motionControls")->setVisible(show);
    for (const auto* id : {"value", "remove", "apply"}) {
      form->widget(id)->setVisible(!show);
    }
  }

  void chooseMotion(MotionField field) {
    if (owner.activeDialog() != nullptr || !visible(motionButton(field))) {
      return;
    }

    const auto row = get<glacier::TableView>("attackMotions")->selectedRow();
    if (row < 0 || row >= std::ssize(motionSlots)) {
      return;
    }

    const auto id = controller.requestMotion(motionSlots.at(static_cast<std::size_t>(row)), field);
    if (!id) {
      return;
    }

    auto names = controller.motionChoices(field);
    names.try_emplace(*id, glacier::trFormat("ID {}", *id));
    objects(Choice::Motion).open(field == MotionField::Image ? glacier::tr("Weapon Image") : glacier::tr("Attack Motion"), std::move(names), *id, false);
  }

  void chooseStart(std::size_t slot) {
    if (!maps.names || !maps.dimensions || owner.activeDialog() != nullptr || !owner.commitProperty()) {
      return;
    }

    const auto position = controller.requestStart(slot);
    if (!position) {
      return;
    }

    auto names = maps.names();
    names.insert_or_assign(0, glacier::tr("None"));
    names.try_emplace(position->mapId, glacier::trFormat("Missing ID {}", position->mapId));
    const std::array titles{glacier::tr("Player Starting Position"), glacier::tr("Boat Starting Position"), glacier::tr("Ship Starting Position"), glacier::tr("Airship Starting Position")};
    objects(Choice::Start).openPosition(titles.at(slot), std::move(names), {.mapId = position->mapId, .x = position->x, .y = position->y}, grouped, [this](ObjectPicker::Position target) {
      return controller.acceptStart({.mapId = target.mapId, .x = target.x, .y = target.y}, maps);
    });
  }

  void showTone() {
    auto* color = get<CheckerboardButton>("windowColor");
    const auto tone = controller.windowTone();
    color->setEnabled(tone.has_value());
    if (!tone) {
      color->setImage({});
      color->setToolTip(glacier::tr("Unavailable"));
      previewTone.reset();
      windowSheet = {};
      return;
    }

    const auto sheet = ResourceManager::instance()->loadSystemImage("Window");
    const bool mz = controller.isMZ();
    if (tone != previewTone || sheet != windowSheet || previewMZ != mz || color->image().isNull()) {
      color->setImage(windowPreview(sheet, *tone, mz));
      previewMZ = mz;
      previewTone = tone;
      windowSheet = sheet;
    }

    color->setToolTip(glacier::trFormat("Red {} · Green {} · Blue {}", tone->at(0), tone->at(1), tone->at(2)));
  }

  void chooseVehicle(std::size_t slot) {
    if (owner.activeDialog() != nullptr || !owner.commitProperty()) {
      return;
    }

    const auto image = controller.requestVehicle(slot);
    if (!image) {
      return;
    }

    if (!vehiclePicker) {
      vehiclePicker = std::make_unique<ImagePicker>();
      vehiclePicker->accepted.connect([this] {
        const auto& choice = vehiclePicker->image();
        if (controller.acceptVehicle(vehiclePicker->selectedImage(), choice.value("characterIndex", 0))) {
          refresh();
        }
      });
    }

    vehiclePicker->setLayoutDirection(owner.layoutDirection());
    vehiclePicker->openCharacter({{"characterName", image->name}, {"characterIndex", image->index}, {"direction", 2}, {"pattern", 1}});
  }

  [[nodiscard]] static bool memberTable(const glacier::TableView& table) {
    return table.objectName() == "partyMembers" || table.objectName() == "magicSkills";
  }

  void showMembers(bool party) {
    using Mode = glacier::TableView::DummyRowMode;
    const auto* key = party ? "partyMembers" : "magicSkills";
    auto* table = get<glacier::TableView>(key);
    table->setHeaders({party ? glacier::tr("Actor") : glacier::tr("Skill Type")});
    table->setDummyRow(Mode::Disabled);
    const auto path = Path{} / key;
    const auto* list = find(path);
    if (list == nullptr || !list->is_array()) {
      return;
    }

    const auto members = controller.members(party, *list);
    const auto& names = members.names;
    for (std::size_t index = 0; index < list->size(); ++index) {
      const auto& value = list->at(index);
      const auto id = SystemController::memberId(value);
      const auto found = names.find(id);
      auto label = found == names.end() ? glacier::trFormat("Missing ID {}", display(value)) : found->second;
      if (label.empty()) {
        label = glacier::trFormat("ID {}", id);
      }

      if (matches(label, display(value))) {
        if (!members.canChoose(id)) {
          unavailableMembers.push_back(path / index);
        }

        rows[table].push_back(path / index);
        table->addRow({std::move(label)});
      }
    }

    if (members.canAdd()) {
      table->setDummyRow(Mode::DoubleClick, party ? glacier::tr("+ Add actor") : glacier::tr("+ Add skill type"));
    }
  }

  void showSettings(const char* group) {
    auto* table = get<glacier::TableView>(group);
    const auto path = Path{} / group;
    const auto* data = find(path);
    if (data != nullptr && !data->is_object()) {
      append(*table, path, *data, caption(group));
      return;
    }

    const auto settings = SystemController::settings(group);
    for (const auto& setting : settings) {
      const auto field = path / std::string(setting.key);
      if (const auto* value = controller.settingValue(field)) {
        append(*table, field, *value, glacier::tr(setting.title));
      }
    }

    if (data != nullptr) {
      for (const auto& [key, value] : data->items()) {
        if (!std::ranges::contains(settings, key, &SystemController::Setting::key)) {
          append(*table, path / key, value, caption(key));
        }
      }
    }
  }

  void showMessages() {
    const Path path("/terms/messages");
    const auto* messages = find(path);
    if (messages == nullptr || !messages->is_object()) {
      return;
    }

    auto& table = *get<glacier::TableView>("messageList");
    for (const auto& term : SystemController::MESSAGE_TERMS) {
      if (const auto item = messages->find(term.key); item != messages->end()) {
        append(table, path / item.key(), *item, glacier::tr(term.title));
      }
    }

    // Keep plugin terms in their original order, including keys with JSON pointer escapes.
    for (const auto& [key, value] : messages->items()) {
      if (!std::ranges::contains(SystemController::MESSAGE_TERMS, key, &SystemController::MessageTerm::key)) {
        append(table, path / key, value, caption(key));
      }
    }
  }

  [[nodiscard]] glacier::GridLayout* commandGrid(std::string_view group, std::string_view name) const {
    const auto* host = form->widget(name);
    auto* grid = host != nullptr ? dynamic_cast<glacier::GridLayout*>(host->layout()) : nullptr;
    if (grid == nullptr) {
      return nullptr;
    }

    const bool available = std::ranges::any_of(grid->cells(), [](const auto& cell) {
      return cell.widget->isVisible();
    });
    form->widget(group)->setVisible(available);
    return available ? grid : nullptr;
  }

  void arrangeForm(const glacier::Rect& bounds) const {
    form->setGeometry(bounds);
    if (category != SystemController::SYSTEM || tabs->currentIndex() != 0) {
      return;
    }

    // Keep all three targets square even when translated labels need different widths.
    float side = bounds.height;
    for (std::size_t slot = 0; slot < SystemController::VEHICLES.size(); ++slot) {
      const auto* button = vehicleButton(slot);
      const auto column = button->parentWidget()->geometry();
      side = glacier::util::min(side, glacier::util::min(column.width, column.bottom() - button->geometry().y));
    }

    side = glacier::util::floor(side);
    if (side <= 0 || vehicleButton(0)->maximumSize().width == side) {
      return;
    }

    for (std::size_t slot = 0; slot < SystemController::VEHICLES.size(); ++slot) {
      vehicleButton(slot)->setMaximumSize({.width = side, .height = side});
    }

    form->setGeometry(bounds);
  }

  void layoutPage(const glacier::Rect& bounds) const {
    arrangeForm(bounds);
    if (category != SystemController::SYSTEM || tabs->currentIndex() != 0) {
      return;
    }

    auto* grid = commandGrid("options", "optionGrid");
    if (grid == nullptr) {
      return;
    }

    // Only pair options when both translated captions fit. Keep hidden engine flags out of the row count.
    std::array<float, 2> widths{};
    int count = 0;
    for (const auto& cell : grid->cells()) {
      if (cell.widget->isVisible()) {
        auto& width = widths.at(static_cast<std::size_t>(count % 2));
        width = glacier::util::max(width, cell.widget->sizeHint().width);
        ++count;
      }
    }

    const auto gap = grid->spacing();
    const int columns = count > 1 && widths.front() + widths.back() + gap <= grid->owner()->geometry().width ? 2 : 1;
    int index = 0;
    for (const auto& cell : grid->cells()) {
      const int slot = cell.widget->isVisible() ? index++ : 0;
      if (cell.row == slot / columns && cell.column == slot % columns) {
        continue;
      }

      const auto entries = grid->cells();
      grid = grid->owner()->setLayout<glacier::GridLayout>();
      grid->setSpacing(gap);
      grid->setMargins({});
      grid->setColumnStretch(0, 1);
      grid->setColumnStretch(1, columns - 1);
      index = 0;
      for (const auto& entry : entries) {
        const int position = entry.widget->isVisible() ? index++ : 0;
        grid->addWidget(entry.widget, position / columns, position % columns);
      }

      arrangeForm(bounds);
      break;
    }
  }

  void showCommands() const {
    auto* menus = commandGrid("menus", "menuGrid");
    auto* categories = commandGrid("categories", "categoryGrid");
    if (menus == nullptr) {
      return;
    }

    // Keep the form's widgets, focus order and signals when switching between MV and MZ.
    const int columns = controller.isMZ() ? 2 : 3;
    if (std::ranges::max(menus->cells(), {}, &glacier::GridLayout::Cell::column).column + 1 != columns) {
      const auto spacing = menus->spacing();
      const auto margins = menus->margins();
      const auto entries = menus->cells();
      menus = menus->owner()->setLayout<glacier::GridLayout>();
      menus->setSpacing(spacing);
      menus->setMargins(margins);
      for (int column = 0; column < columns; ++column) {
        menus->setColumnStretch(column, 1);
      }

      int index = 0;
      for (const auto& entry : entries) {
        menus->addWidget(entry.widget, index / columns, index % columns);
        ++index;
      }
    }

    // Measure again after translation. Both MZ groups share their column widths.
    const bool align = controller.isMZ() && categories != nullptr;
    std::array<float, 2> widths{};
    for (const auto* grid : {menus, categories}) {
      if (grid == nullptr) {
        continue;
      }

      for (const auto& cell : grid->cells()) {
        auto size = cell.widget->minimumSize();
        if (size.width > 0) {
          size.width = 0;
          cell.widget->setMinimumSize(size);
        }

        if (align && cell.widget->isVisible()) {
          auto& width = widths.at(static_cast<std::size_t>(cell.column));
          width = glacier::util::max(width, cell.widget->sizeHint().width);
        }
      }
    }

    if (align) {
      for (const auto* grid : {menus, categories}) {
        for (const auto& cell : grid->cells()) {
          auto size = cell.widget->minimumSize();
          size.width = widths.at(static_cast<std::size_t>(cell.column));
          cell.widget->setMinimumSize(size);
        }
      }
    }
  }

  void populate() {
    for (auto& [table, paths] : rows) {
      table->clearRows();
      paths.clear();
      table->setHeaders(category == SystemController::TERMS ? std::vector{glacier::tr("Type"), glacier::tr("Text")} : std::vector{glacier::tr("Setting"), glacier::tr("Value")});
    }

    if (category == SystemController::TERMS) {
      showMessages();
      return;
    }

    const auto type = glacier::tr("Type");
    const auto filename = glacier::tr("Filename");
    // Both columns start at equal widths. Reserve the header insets without resetting user widths.
    constexpr float headerInsets = 6.F + 4.F;
    const float columnWidth = glacier::util::max(glacier::measureDefaultText(type).width, glacier::measureDefaultText(filename).width) + headerInsets;
    for (auto* id : {"music", "sounds"}) {
      auto* table = get<glacier::TableView>(id);
      table->setHeaders({type, filename});
      auto minimum = table->minimumSize();
      minimum.width = columnWidth * static_cast<float>(table->columnCount());
      table->setMinimumSize(minimum);
      table->setToolTip(glacier::tr("Double-click a sound or press Enter to choose and preview audio."));
    }

    auto* music = get<glacier::TableView>("music");
    for (const auto& cue : SystemController::MUSIC_CUES) {
      const Path path(cue.path);
      if (const auto* value = find(path); value != nullptr) {
        append(*music, path, *value, glacier::tr(cue.title));
      }
    }

    unavailableMembers.clear();
    showMembers(true);
    showMembers(false);
    // Keep user-resized columns until switching to a different engine.
    if (mzColumns != controller.isMZ()) {
      mzColumns = controller.isMZ();
      get<glacier::TableView>("editor")->setFirstColumnWidth(mzColumns ? 218.F : 0.F);
    }

    if (controller.isMZ()) {
      showSettings("editor");
      showSettings("advanced");
    }

    const auto battleMode = controller.battleMode();
    showRadioChoices(battleMode);
    showMotions();
    showVehicles();
    showTone();
    showStarts();
    get<glacier::PushButton>("titleImages")->setEnabled(controller.hasImages(true));
    get<glacier::PushButton>("battleImages")->setEnabled(controller.hasImages(false));
    showCommands();

    for (const auto& [key, value] : controller.document().items()) {
      if (controller.isMZ() && (key == "editor" || key == "advanced")) {
        continue;
      }

      if (key == "battleSystem" && battleMode && query.empty()) {
        continue;
      }

      if (const auto size = controller.assetSize(key); query.empty() && size && SystemController::preset(key, *size)) {
        continue;
      }

      if (key == "terms" || key == "variables" || key == "switches" || std::ranges::contains(TypeList::KEYS, key) || key == "gameTitle" || key == "currencyUnit" || key == "menuCommands" ||
          key == "itemCategories" || (form->widget(key) != nullptr && value.is_boolean())) {
        continue;
      }

      const auto path = Path{} / key;
      if (key == "boat" || key == "ship" || key == "airship") {
        for (const auto& [field, item] : value.items()) {
          if (field == "bgm" || handledStart(key, field) || ((field == "characterName" || field == "characterIndex") && query.empty() && vehicleImageAvailable(key))) {
            continue;
          }

          append(*get<glacier::TableView>("advanced"), path / field, item, caption(key) + " · " + caption(field));
        }

        continue;
      }

      std::string target = "advanced";
      if (key == "attackMotions" && value.is_array()) {
        continue;
      }

      if (key == "partyMembers" || key == "magicSkills" || key == "windowTone" || SystemController::musicCategory(path)) {
        continue;
      }

      if (key == "sounds" || key == "editor") {
        target = key;
      } else if (handledStart({}, key)) {
        continue;
      } else if (key.starts_with("title") || key.starts_with("battle")) {
        target = "screens";
      } else if (key.starts_with("test")) {
        target = "test";
      } else if (key == "versionId" || key == "editMapId" || key == "locale") {
        target = "editor";
      }

      auto name = target == key && value.is_structured() ? std::string{} : caption(key);
      append(*get<glacier::TableView>(target), path, value, std::move(name));
    }
  }

  void select(glacier::TableView& table, int row) {
    const auto& paths = rows[&table];
    if (row < 0 || row >= int(paths.size())) {
      return;
    }

    const bool motion = table.objectName() == "attackMotions";
    const auto* value = controller.settingValue(paths.at(static_cast<std::size_t>(row)));
    if (value == nullptr && !motion) {
      return;
    }

    const bool loading = std::exchange(updating, true);
    for (auto& [other, unused] : rows) {
      if (other != &table) {
        other->setSelectedRow(-1);
      }
    }

    selected = paths.at(static_cast<std::size_t>(row));
    initialText.reset();
    if (category == SystemController::SYSTEM) {
      showMotionControls(motion);
    }

    if (motion) {
      form->widget("audio")->setVisible(false);
      get<glacier::Label>("selection")->setText(std::string(table.cellText(row, 0)));
      const auto& entry = motions.at(motionSlots.at(static_cast<std::size_t>(row)));
      for (const auto field : {MotionField::Type, MotionField::Image}) {
        const bool image = field == MotionField::Image;
        auto* button = motionButton(field);
        button->setEnabled((image ? entry.image : entry.type).has_value());
        button->setText(std::string(table.cellText(row, image ? 2 : 1)));
      }

      arrangeForm(owner.geometry());
    } else if (category == SystemController::TERMS) {
      auto* edit = get<glacier::LineEdit>("messageText");
      edit->setEnabled(value->is_string());
      edit->setText(display(*value));
    } else {
      const bool audio = (table.objectName() == "music" || table.objectName() == "sounds") && selected.back() == "name";
      form->widget("audio")->setVisible(audio);
      if (audio) {
        for (std::size_t index = 0; index < initialMixer.size(); ++index) {
          const auto* key = SystemController::AUDIO_KEYS.at(index);
          auto* control = get<glacier::SpinBox>(key);
          const auto* item = find(selected.parent_pointer() / key);
          control->setEnabled(item && item->is_number_integer() && *item >= control->minimum() && *item <= control->maximum());
          control->setValue(control->isEnabled() ? item->get<int>() : 0);
          initialMixer.at(index) = control->value();
        }
      }

      arrangeForm(owner.geometry());
      const bool member = SystemController::isMember(selected);
      get<glacier::Label>("selection")->setText(member ? glacier::trFormat("ID {}", display(*value)) : std::string(table.cellText(row, 0)));
      auto* edit = get<glacier::LineEdit>("value");
      edit->clearHistory();
      edit->setReadOnly(member);
      edit->setText(member ? std::string(table.cellText(row, 0)) : display(*value));
      edit->setEnabled(member || !value->is_boolean());
      if (!member && edit->isEnabled()) {
        initialText = edit->text();
      }

      auto* apply = get<glacier::PushButton>("apply");
      apply->setEnabled(!member || !std::ranges::contains(unavailableMembers, selected));
      const auto action = value->is_boolean() ? glacier::tr("Toggle") : glacier::tr("Apply");
      apply->setText(member ? glacier::tr("Choose…") : action);
      get<glacier::PushButton>("remove")->setEnabled(member);
    }

    updating = loading;
  }

  void showSection() {
    if (!tabs) {
      return;
    }

    const int page = tabs->currentIndex();
    section = page;
    if (category == SystemController::TERMS) {
      for (int i = 0; i < int(TERM_SECTIONS.size()); ++i) {
        form->widget(TERM_SECTIONS[i])->setVisible(i == page);
      }
    } else {
      for (int i = 0; i < int(SYSTEM_SECTIONS.size()); ++i) {
        form->widget(SYSTEM_SECTIONS[i])->setVisible(i == page);
      }

      const auto* members = get<glacier::TableView>(page == 0 ? "partyMembers" : "magicSkills");
      get<glacier::PushButton>("add")->setText(page == 0 ? glacier::tr("Add Actor") : glacier::tr("Add Skill Type"));
      get<glacier::PushButton>("add")->setEnabled(members->isDummyRow(members->rowCount()));
    }

    layoutPage(owner.geometry());
    const auto* listName = page == 0 ? "partyMembers" : "magicSkills";
    auto* first = get<glacier::TableView>(category == SystemController::TERMS ? "messageList" : listName);
    // Keep the preferred list when populated. Otherwise follow the page, independent of allocation order.
    const bool needsFallback = first->rowCount() == 0;
    const auto position = [](const glacier::TableView& table) {
      const auto bounds = table.geometry();
      return std::pair{bounds.y, bounds.x};
    };

    for (auto& [table, paths] : rows) {
      if (!visible(table)) {
        continue;
      }

      const auto it = std::ranges::find(paths, selected);
      if (it != paths.end()) {
        first = table;
        break;
      }

      if (needsFallback && table->rowCount() > 0 && (first->rowCount() == 0 || position(*table) < position(*first))) {
        first = table;
      }
    }

    const auto& paths = rows[first];
    if (!paths.empty()) {
      const auto it = std::ranges::find(paths, selected);
      const int row = it == paths.end() ? 0 : int(it - paths.begin());
      first->setSelectedRow(row);
      select(*first, row);
    } else {
      selected = Path{};
      auto* edit = get<glacier::LineEdit>(category == SystemController::TERMS ? "messageText" : "value");
      edit->setEnabled(false);
      edit->setText("");
      if (category == SystemController::SYSTEM) {
        showMotionControls(false);
        form->widget("audio")->setVisible(false);
        get<glacier::Label>("selection")->setText(glacier::tr("Select a setting"));
        get<glacier::PushButton>("apply")->setEnabled(false);
        get<glacier::PushButton>("remove")->setEnabled(false);
      }
    }
  }

  void refresh() {
    cancelResize();
    if (controller.category() < SystemController::SYSTEM || controller.category() > SystemController::TERMS) {
      return;
    }

    if (auto* picker = owner.activeDialog(); picker != nullptr) {
      picker->reject();
    }

    controller.refresh();
    updating = true;
    if (category != controller.category() && !load()) {
      updating = false;
      return;
    }

    if (category == SystemController::TYPES) {
      types();
    } else {
      if (category == SystemController::SYSTEM) {
        tabs->setTabText(0, glacier::tr("System"));
        tabs->setTabText(1, glacier::tr("Commands and Settings"));
      } else {
        constexpr std::array titles{"Basic Statuses", "Parameters", "Commands", "Messages"};
        for (int i = 0; i < int(titles.size()); ++i) {
          tabs->setTabText(i, glacier::tr(titles[i]));
        }
      }

      for (auto* widget : fields) {
        const auto path = "/" + std::string(widget->objectName());
        if (auto* edit = dynamic_cast<glacier::LineEdit*>(widget)) {
          auto text = controller.fieldText(path);
          edit->setEnabled(text.has_value());
          edit->setText(std::move(text).value_or(""));
        } else if (auto* check = dynamic_cast<glacier::CheckBox*>(widget)) {
          const auto flag = controller.flag(path);
          check->setVisible(flag.has_value());
          check->setChecked(flag.value_or(false));
        }
      }

      populate();
      showSection();
    }

    updating = false;
  }

  [[nodiscard]] Json mixerValues() const {
    Json audio;
    if (form->widget("audio")->isVisible()) {
      audio = Json::object();
      for (const auto* key : SystemController::AUDIO_KEYS) {
        const auto* spin = get<glacier::SpinBox>(key);
        if (spin->isEnabled()) {
          audio.emplace(key, spin->previewValue());
        }
      }
    }

    return audio;
  }

  bool chooseAudio(const glacier::TableView& table) {
    if (category != SystemController::SYSTEM || owner.activeDialog() != nullptr || table.selectedRow() < 0 || (table.objectName() != "music" && table.objectName() != "sounds") ||
        !form->widget("audio")->isVisible()) {
      return false;
    }

    const auto draft = controller.requestAudio(selected, get<glacier::LineEdit>("value")->text(), mixerValues());
    if (!draft) {
      return false;
    }

    if (!audioPicker) {
      audioPicker = std::make_unique<AudioPicker>();
      audioPicker->rejected.connect([this] {
        controller.cancelAudio();
      });
      audioPicker->accepted.connect([this] {
        if (controller.acceptAudio(audioPicker->audio(), audioPicker->initialAudio())) {
          refresh();
        }
      });
    }

    audioPicker->open(draft->category, draft->cue);
    if (!audioPicker->isOpen()) {
      controller.cancelAudio();
      return false;
    }

    return true;
  }

  bool apply(const Path& destination = Path{}) {
    if (category != SystemController::SYSTEM || selected.empty()) {
      return false;
    }

    if (SystemController::isMember(selected)) {
      chooseMember(false);
      return false;
    }

    const auto audio = mixerValues();
    const auto result = controller.apply(selected, get<glacier::LineEdit>("value")->text(), audio);
    if (result == SystemController::Result::InvalidNumber) {
      get<glacier::Label>("selection")->setText(glacier::tr("Enter a valid number."));
      return false;
    }

    if (result == SystemController::Result::Applied && !destination.empty()) {
      selected = destination;
    }

    refresh();
    return result == SystemController::Result::Applied;
  }

  void chooseMember(bool add) {
    if (owner.activeDialog() != nullptr || (!add && !SystemController::isMember(selected))) {
      return;
    }

    const bool party = tabs->currentIndex() == 0;
    auto names = controller.requestMember(party, add ? Path{} : selected);
    if (names.empty()) {
      return;
    }

    const auto* value = add ? nullptr : find(selected);
    const int id = value != nullptr ? SystemController::memberId(*value) : 0;
    const int initial = names.contains(id) ? id : names.begin()->first;
    objects(Choice::Member).open(party ? glacier::tr("Actor") : glacier::tr("Skill Type"), std::move(names), initial, grouped);
  }

  void removeMember() {
    if (controller.removeMember(selected)) {
      refresh();
    }
  }

  void chooseImages(bool title) {
    if (!owner.commitProperty()) {
      return;
    }

    if (const auto pair = controller.requestImages(title)) {
      owner.imagePairRequested.emit(title ? "titles1" : "battlebacks1", title ? "titles2" : "battlebacks2", pair->first, pair->second);
    }
  }
};

SystemRecords::SystemRecords(DatabasePages& pages, SystemController::ActorNames actors)
: m(std::make_unique<Impl>(*this, pages, std::move(actors))) {}

SystemRecords::~SystemRecords() = default;

void SystemRecords::setStartMaps(StartMaps maps, bool grouped) {
  m->maps = std::move(maps);
  m->grouped = grouped;
  if (m->category == SystemController::SYSTEM) {
    refresh();
  }
}

ObjectPicker* SystemRecords::activeStart() const {
  return m->pickerMode == Impl::Choice::Start && m->objectPicker && m->objectPicker->isOpen() ? m->objectPicker.get() : nullptr;
}

glacier::Dialog* SystemRecords::activeDialog() const {
  if (m->objectPicker && m->objectPicker->isOpen()) {
    return m->objectPicker.get();
  }

  if (m->audioPicker && m->audioPicker->isOpen()) {
    return m->audioPicker.get();
  }

  return activeImage();
}

bool SystemRecords::handleDialog(const glacier::render::InputEvent& event, glacier::Rect viewport) const {
  if (m->audioPicker && m->audioPicker->isOpen()) {
    m->audioPicker->handle(event, viewport);
    return true;
  }

  if (m->objectPicker && m->objectPicker->isOpen()) {
    return m->objectPicker->handle(event);
  }

  auto* image = activeImage();
  return image != nullptr && image->handle(event);
}

ImagePicker* SystemRecords::activeImage() const {
  return m->vehiclePicker && m->vehiclePicker->isOpen() ? m->vehiclePicker.get() : nullptr;
}

void SystemRecords::refresh() {
  m->refresh();
}

glacier::LineEdit* SystemRecords::propertyInput() const {
  if (m->category == SystemController::TYPES) {
    return activeNumberEditor(m->numbers);
  }

  if (m->category != SystemController::SYSTEM || m->selected.empty() || !m->initialText) {
    return nullptr;
  }

  if (m->form->widget("audio")->isVisible()) {
    if (auto* input = activeNumberEditor(m->numbers)) {
      return input;
    }
  }

  auto* field = m->get<glacier::LineEdit>("value");
  const bool history = field->isFocused() && (field->canUndo() || field->canRedo());
  return history || field->text() != *m->initialText ? field : nullptr;
}

bool SystemRecords::hasPendingProperty() const {
  if (m->category != SystemController::SYSTEM || m->selected.empty() || !m->initialText) {
    return false;
  }

  if (m->get<glacier::LineEdit>("value")->text() != *m->initialText) {
    return true;
  }

  if (m->form->widget("audio")->isVisible()) {
    for (std::size_t index = 0; index < m->initialMixer.size(); ++index) {
      const auto* spin = m->get<glacier::SpinBox>(SystemController::AUDIO_KEYS.at(index));
      if (spin->isEnabled() && spin->previewValue() != m->initialMixer.at(index)) {
        return true;
      }
    }
  }

  return false;
}

bool SystemRecords::commitProperty() {
  return !hasPendingProperty() || m->apply();
}

void SystemRecords::filter(std::string_view text, bool byName) {
  if (m->query == text && m->byName == byName) {
    return;
  }

  m->query = text;
  m->byName = byName;
  refresh();
}

bool SystemRecords::setWindowTone(const std::array<int, 3>& tone) {
  if (!m->controller.acceptTone(tone)) {
    return false;
  }

  refresh();
  return true;
}

void SystemRecords::setImagePair(const std::string& first, const std::string& second) {
  if (m->controller.acceptImages(first, second)) {
    refresh();
  }
}

void SystemRecords::setGeometry(const glacier::Rect& bounds) {
  glacier::Widget::setGeometry(bounds);
  m->layoutPage(bounds);
}

bool SystemRecords::handle(const glacier::render::InputEvent& event, glacier::Rect viewport) {
  using enum glacier::render::InputEventType;
  if (!isVisible() || m->category != m->controller.category() || m->category < 0) {
    return false;
  }

  if (event.type == MouseMove || event.type == MouseDown || event.type == MouseUp) {
    m->pointer = {event.x, event.y};
  }

  if ((event.type == MouseDown || event.type == MouseWheel) && !viewport.contains(m->pointer)) {
    return false;
  }

  if (event.type == KeyEscape && m->initialText && m->category == SystemController::SYSTEM && !m->selected.empty()) {
    auto* field = m->get<glacier::LineEdit>("value");
    if (field->isFocused()) {
      field->setText(*m->initialText);
      field->clearHistory();
      return true;
    }
  }

  if (event.type == KeyEscape && !m->pendingType.empty()) {
    m->cancelResize();
    return true;
  }

  if (m->tabs && m->tabs->handleEvent(event)) {
    return true;
  }

  if (event.type == KeyEnter && m->category == SystemController::SYSTEM && visible(m->form->widget("value")) && m->get<glacier::LineEdit>("value")->isFocused()) {
    m->apply();
    return true;
  }

  for (auto& [table, paths] : m->rows) {
    if (!visible(table)) {
      continue;
    }

    if (table->handleScrollBarEvent(event)) {
      return true;
    }

    if (event.type == MouseMove) {
      table->handleMouseMove(m->pointer);
    }

    if (event.type == MouseWheel && table->handleWheel(event.y, m->pointer)) {
      return true;
    }

    if (event.type == MouseDown && event.button == 1 && table->geometry().contains(m->pointer)) {
      for (auto* widget : glacier::FocusChain(*m->form).tabStops()) {
        widget->setFocused(widget == table);
      }

      const bool handled = table->handleClick(m->pointer, event.clicks);
      if (handled && event.clicks == 2 && table->selectedRow() >= 0 && table->rowRect(table->selectedRow()).contains(m->pointer)) {
        if (Impl::memberTable(*table)) {
          m->chooseMember(false);
        } else {
          m->chooseAudio(*table);
        }
      }

      if (handled && event.clicks == 2 && table->objectName() == "attackMotions") {
        const float imageStart = table->geometry().x + table->columnWidth(0) + table->columnWidth(1);
        m->chooseMotion(m->pointer.x >= imageStart ? MotionField::Image : MotionField::Type);
      }

      return handled;
    }

    if (!table->isFocused()) {
      continue;
    }

    if (event.type == KeyUp || event.type == KeyDown) {
      const auto row = table->selectedRow() + (event.type == KeyDown ? 1 : -1);
      if (row >= 0 && row < table->rowCount()) {
        table->setSelectedRow(row);
      }

      return true;
    }

    if (event.type == KeyEnter && m->chooseAudio(*table)) {
      return true;
    }

    if (Impl::memberTable(*table) && table->selectedRow() >= 0) {
      if (event.type == KeyEnter) {
        m->chooseMember(false);
        return true;
      }

      if (event.type == KeyDelete) {
        m->removeMember();
        return true;
      }
    }

    if (event.type == KeyEnter && table->objectName() == "attackMotions") {
      m->chooseMotion(MotionField::Type);
      return true;
    }

    if (event.type == KeyDelete && m->category == SystemController::TYPES && table->selectedRow() >= 0) {
      m->get<glacier::LineEdit>(std::string(table->objectName()) + "Name")->setText("");
      return true;
    }
  }

  if (event.type == MouseWheel && m->category == SystemController::SYSTEM && m->form->widget("audio")->isVisible()) {
    for (const auto* key : SystemController::AUDIO_KEYS) {
      if (m->get<glacier::SpinBox>(key)->handleWheel(event.y, m->pointer)) {
        return true;
      }
    }
  }

  if (event.type == MouseWheel && m->category == SystemController::TYPES) {
    for (const auto* key : TypeList::KEYS) {
      if (m->get<glacier::SpinBox>(std::string(key) + "Max")->handleWheel(event.y, m->pointer)) {
        return true;
      }
    }
  }

  // A scrolled form can extend behind the database footer. A release
  // there must clear the press without activating the hidden control.
  if (event.type == MouseUp && event.button == 1 && !viewport.contains(m->pointer)) {
    const auto* active = glacier::FocusChain(*m->form).current();
    if (active != nullptr && active->isPressed()) {
      m->form->handleEvent({.type = FocusLost});
      return true;
    }
  }

  return m->form->handleEvent(event);
}

void SystemRecords::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (isVisible() && m->category >= 0 && m->category == m->controller.category()) {
    m->form->render(renderer, theme);
  }
}
} // namespace editor
