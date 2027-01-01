#include "Editor/Database/AnimationEditor.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/App/ViewInput.hpp"
#include "Editor/Database/AnimationController.hpp"
#include "Editor/Database/AnimationRecord.ui.hpp"
#include "Editor/Database/RecordSelection.hpp"
#include "Editor/Graphics/AnimationType.hpp"
#include "Editor/Picker/AudioPicker.hpp"
#include "Editor/Picker/ImagePicker.hpp"
#include "Editor/Picker/MediaDirectory.hpp"
#include "Editor/Picker/ObjectPicker.hpp"
#include "Editor/Project/AudioCategory.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "Editor/Widgets/EllipsisButton.hpp"
#include "glacier/core/Signal.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/layout/SizePolicy.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/GroupBox.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/containers/ScrollArea.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/DoubleSpinBox.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include <array>
#include <cstddef>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace editor {
namespace {
namespace render = glacier::render;
namespace util = glacier::util;
using Json = DatabasePages::Json;
using glacier::Rect;
using glacier::tr;
using glacier::trFormat;

constexpr std::array SHEETS{"animation1Name", "animation2Name"};
constexpr std::array SETTINGS{"animation1Hue", "animation2Hue", "scale", "speed", "offsetX", "offsetY"};
constexpr std::array AXES{"x", "y", "z"};
constexpr std::array ROTATION_KEYS{"rotationX", "rotationY", "rotationZ"};

bool editable(const Json& row, const char* key) {
  return !row.contains(key) || row.at(key).is_string();
}

void showAsset(glacier::PushButton& button, const Json& row, const char* key) {
  const auto name = record::text(row, key);
  button.setText(name.empty() ? tr("(None)") : name);
  button.setToolTip(name);
  button.setEnabled(editable(row, key));
}

bool validNumber(const Json& value, double low, double high) {
  return value.is_number() && value >= low && value <= high;
}
} // namespace

struct AnimationEditor::Impl {
  AnimationEditor* owner;
  record::AnimationController controller;
  glacier::ScrollArea* scroll{};
  glacier::JsonLayout* form{};
  glacier::LineEdit* name{};
  glacier::Label* placementLabel{};
  glacier::ComboBox* placement{};
  glacier::CheckBox* alignBottom{};
  glacier::GroupBox* images{};
  glacier::GroupBox* particles{};
  std::array<glacier::PushButton*, 2> sheetButtons{};
  std::array<glacier::SpinBox*, SETTINGS.size()> numbers{};
  std::array<glacier::DoubleSpinBox*, AXES.size()> rotation{};
  glacier::PushButton* frameLimit{};
  glacier::PushButton* effectName{};
  std::unique_ptr<AudioPicker> soundPicker;
  std::unique_ptr<ImagePicker> imagePicker;
  std::unique_ptr<ObjectPicker> effectPicker;
  std::unique_ptr<ObjectPicker> framePicker;
  MediaDirectory directory;
  std::size_t sheet{};
  Rect preview{};
  ViewPointer pointer;
  bool rtl{};
  bool cells{};
  bool loaded{};
  bool updating{};
  bool pending{};
  glacier::ScopedConnection translation;

  Impl(AnimationEditor& view, DatabasePages& pages)
  : owner(&view)
  , controller(pages)
  , scroll(view.emplaceChild<glacier::ScrollArea>())
  , form(scroll->emplaceChild<glacier::JsonLayout>()) {
    scroll->setObjectName("animationSettings");
    scroll->setContentWidget(form);
    form->factory().registerNative<EllipsisButton>();
    FormBindings bindings(*form, "AnimationRecord");
    if (!bindings.load<glacier::generated::ANIMATION_RECORD>()) {
      return;
    }

    bindings.bind(name, "name");
    bindings.bind(placementLabel, "placementLabel");
    bindings.bind(placement, "placement");
    bindings.bind(alignBottom, "alignBottom");
    bindings.bind(images, "sheets");
    bindings.bind(particles, "particles");
    bindings.bind(frameLimit, "frameLimit");
    bindings.bind(effectName, "effectName");
    for (std::size_t index = 0; index < SHEETS.size(); ++index) {
      bindings.bind(sheetButtons.at(index), SHEETS.at(index));
    }

    for (std::size_t index = 0; index < SETTINGS.size(); ++index) {
      bindings.bind(numbers.at(index), SETTINGS.at(index));
    }

    for (std::size_t index = 0; index < AXES.size(); ++index) {
      bindings.bind(rotation.at(index), ROTATION_KEYS.at(index));
    }

    if (!bindings.valid()) {
      return;
    }

    loaded = true;
    for (auto* button : {sheetButtons.front(), sheetButtons.back(), frameLimit, effectName}) {
      button->setSizePolicy(glacier::SizePolicy::Ignored, glacier::SizePolicy::Preferred);
    }

    name->textChanged.connect([this](std::string_view text) {
      if (canEdit()) {
        static_cast<void>(controller.write("name", std::string(text)));
      }
    });

    placement->currentIndexChanged.connect([this](int index) {
      if (index >= 0) {
        write(cells ? "position" : "displayType", index);
      }
    });

    alignBottom->toggled.connect([this](bool enabled) {
      if (!cells) {
        write("alignBottom", enabled);
      }
    });

    for (std::size_t index = 0; index < SETTINGS.size(); ++index) {
      numbers.at(index)->valueChanged.connect([this, index](int value) {
        if (cells == (index < SHEETS.size())) {
          write(SETTINGS.at(index), value);
        }
      });
    }

    for (std::size_t index = 0; index < AXES.size(); ++index) {
      auto* spin = rotation.at(index);
      spin->setSizePolicy(glacier::SizePolicy::Ignored, glacier::SizePolicy::Preferred);
      spin->setSingleStep(1);
      spin->valueChanged.connect([this, index](double value) {
        if (canEdit() && controller.rotate(AXES.at(index), value)) {
          owner->previewChanged.emit();
        }
      });
    }

    for (std::size_t index = 0; index < sheetButtons.size(); ++index) {
      sheetButtons.at(index)->clicked.connect([this, index] {
        chooseSheet(index);
      });
    }

    frameLimit->clicked.connect([this] {
      chooseFrames();
    });
    effectName->clicked.connect([this] {
      chooseEffect();
    });
    translation = glacier::translations().changed.connectScoped([this] {
      refresh();
    });
  }

  [[nodiscard]] bool canEdit() {
    if (!loaded || updating || !owner->isVisible()) {
      return false;
    }

    if (controller.canEdit()) {
      return true;
    }

    if (controller.rebind()) {
      refresh();
    }

    return false;
  }

  [[nodiscard]] bool current() const {
    return loaded && !updating && owner->isVisible() && controller.current();
  }

  void write(const char* key, Json value) {
    if (canEdit() && controller.write(key, std::move(value))) {
      owner->previewChanged.emit();
    }
  }

  void refresh() {
    if (!loaded) {
      return;
    }

    const auto& row = controller.row();
    scroll->setVisible(row.is_object());
    if (!row.is_object()) {
      return;
    }

    updating = true;
    cells = controller.cells();
    images->setVisible(cells);
    particles->setVisible(!cells);
    name->setEnabled(editable(row, "name"));
    name->setText(record::text(row, "name"));
    placementLabel->setText(cells ? tr("Position") : tr("Display Type"));
    if (cells) {
      placement->setItems({tr("Head"), tr("Center"), tr("Feet"), tr("Screen")});
    } else {
      placement->setItems({tr("For Each Target"), tr("For All Targets"), tr("Screen")});
    }

    const auto* key = cells ? "position" : "displayType";
    const int mode = record::integer(row, key, 0);
    placement->setEnabled(!row.contains(key) || (row.at(key).is_number_integer() && row.at(key) >= 0 && row.at(key) < placement->items().size()));
    placement->setCurrentIndex(placement->isEnabled() ? mode : -1);
    alignBottom->setVisible(!cells);
    alignBottom->setEnabled(!row.contains("alignBottom") || row.at("alignBottom").is_boolean());
    alignBottom->setChecked(record::flag(row, "alignBottom"));

    for (std::size_t index = 0; index < SETTINGS.size(); ++index) {
      const auto* field = SETTINGS.at(index);
      auto* spin = numbers.at(index);
      const int fallback = index == 2 || index == 3 ? 100 : 0;
      const bool valid = !row.contains(field) || (row.at(field).is_number_integer() && validNumber(row.at(field), spin->minimum(), spin->maximum()));
      spin->setEnabled(valid);
      spin->setValue(valid ? record::integer(row, field, fallback) : fallback);
    }

    if (cells) {
      for (std::size_t index = 0; index < SHEETS.size(); ++index) {
        showAsset(*sheetButtons.at(index), row, SHEETS.at(index));
      }

      const auto& frames = row.at("frames");
      frameLimit->setText(std::to_string(frames.size()));
      frameLimit->setEnabled(frames.is_array() && frames.size() < static_cast<std::size_t>(std::numeric_limits<int>::max()));
    } else {
      showAsset(*effectName, row, "effectName");
      const auto& angles = record::field(row, "rotation");
      for (std::size_t index = 0; index < AXES.size(); ++index) {
        auto* spin = rotation.at(index);
        const auto* axis = AXES.at(index);
        const auto& angle = record::field(angles, axis);
        const bool valid = !row.contains("rotation") || (angles.is_object() && (!angles.contains(axis) || validNumber(angle, spin->minimum(), spin->maximum())));
        spin->setEnabled(valid);
        spin->setValue(valid && angle.is_number() ? angle.get<double>() : 0);
      }
    }

    updating = false;
    owner->setGeometry(owner->geometry());
    // Switching between cells and particles can leave the scroll viewport unchanged.
    // Refresh child hit targets before the next input event, even before painting.
    form->setGeometry(form->geometry());
  }

  void chooseSheet(std::size_t index) {
    if (!canEdit() || !cells || owner->editingOverlay() || !sheetButtons.at(index)->isEnabled()) {
      return;
    }

    if (!imagePicker) {
      imagePicker = std::make_unique<ImagePicker>();
      imagePicker->accepted.connect([this] {
        const auto& key = imagePicker->selectedImage();
        if (current() && ResourceManager::validSheetName(key) && key != record::text(controller.row(), SHEETS.at(sheet))) {
          write(SHEETS.at(sheet), key);
          refresh();
        }
      });
    }

    if (!controller.begin()) {
      return;
    }

    sheet = index;
    const auto folder = controller.project() / "img" / "animations";
    const int hue = numbers.at(index)->value();
    imagePicker->open("animations", record::text(controller.row(), SHEETS.at(index)), [folder, hue](std::string_view key) {
      return ResourceManager::instance()->loadProjectImage(folder, std::string(key) + ".png", hue);
    });
  }

  void showEffects() const {
    ObjectPicker::Objects choices{{0, tr("(None)")}};
    const auto name = record::text(controller.row(), "effectName");
    int id = 0;
    for (const auto& entry : directory.entries()) {
      const int next = static_cast<int>(choices.size());
      choices.emplace(next, entry.folder ? entry.label + "/" : entry.label);
      if (!entry.folder && entry.key == name) {
        id = next;
      }
    }

    if (!name.empty() && id == 0) {
      id = static_cast<int>(choices.size());
      choices.emplace(id, trFormat("{} (current)", name));
    }

    effectPicker->open(tr("Select Particle Effect"), std::move(choices), id, false);
  }

  void acceptEffect() {
    if (!current()) {
      return;
    }

    const int id = effectPicker->selectedId();
    std::string name;
    if (id > 0 && std::cmp_less_equal(id, directory.entries().size())) {
      const auto& entry = directory.entries().at(static_cast<std::size_t>(id - 1));
      if (entry.folder) {
        const auto folder = entry.label;
        if (directory.enter(folder)) {
          showEffects();
        }

        return;
      }

      if (!directory.available(entry.path)) {
        return;
      }

      name = entry.key;
    } else if (id != 0) {
      return;
    }

    if (record::text(controller.row(), "effectName") != name) {
      write("effectName", std::move(name));
      refresh();
    }
  }

  void chooseEffect() {
    if (!canEdit() || cells || owner->editingOverlay() || !effectName->isEnabled()) {
      return;
    }

    if (!effectPicker) {
      effectPicker = std::make_unique<ObjectPicker>();
      effectPicker->accepted.connect([this] {
        acceptEffect();
      });
    }

    if (!controller.begin()) {
      return;
    }

    directory.open(controller.project(), "effects", record::text(controller.row(), "effectName"), MediaDirectory::Type::Effect);
    showEffects();
  }

  [[nodiscard]] std::optional<std::string> checkFrames(int count) const {
    using enum record::AnimationController::Resize;
    switch (controller.checkFrames(count)) {
    case Ready:
      return std::string{};
    case InvalidCount:
      return trFormat("Choose a frame count between 1 and {}.", MAX_CELL_FRAMES);
    case TimingConflict:
      return trFormat("Check the timings and move or delete any keys after frame {} before reducing the frame count.", count);
    case Stale:
      return tr("The animation has changed. Reopen Max Frames and try again.");
    }

    return std::nullopt;
  }

  void chooseFrames() {
    if (!canEdit() || !cells || owner->editingOverlay() || !frameLimit->isEnabled()) {
      return;
    }

    if (!framePicker) {
      framePicker = std::make_unique<ObjectPicker>();
      framePicker->accepted.connect([this] {
        if (current() && controller.resize(framePicker->maximum())) {
          owner->previewChanged.emit();
          refresh();
        }
      });
    }

    if (!controller.begin()) {
      return;
    }

    const auto& frames = controller.row().at("frames");
    ObjectPicker::Objects rows;
    for (std::size_t index = 0; index < frames.size(); ++index) {
      rows.emplace(static_cast<int>(index + 1), trFormat("{} cells", frames.at(index).size()));
    }

    framePicker->openMaximum(
        tr("Max Frames"), std::move(rows), 1, false, util::max(1, static_cast<int>(frames.size())),
        [this](int count) {
          return checkFrames(count);
        },
        1, MAX_CELL_FRAMES);
  }
};

AnimationEditor::AnimationEditor(DatabasePages& pages)
: m_state(std::make_unique<Impl>(*this, pages)) {}

AnimationEditor::~AnimationEditor() = default;

bool AnimationEditor::ready() const {
  return m_state->loaded;
}

void AnimationEditor::setRecord(std::string path) {
  closeOverlay();
  if (m_state->controller.select(std::move(path))) {
    m_state->scroll->setScrollOffsetY(0);
  }

  m_state->refresh();
}

void AnimationEditor::setGeometry(const Rect& bounds) {
  Widget::setGeometry(bounds);
  if (m_state->rtl != isRightToLeft()) {
    m_state->rtl = isRightToLeft();
    m_state->pending = false;
    m_state->pointer = {};
    if (m_state->placement != nullptr) {
      m_state->placement->hidePopup();
    }
  }

  constexpr float gap = 6;
  if (bounds.width >= 500) {
    const float width = util::clamp(bounds.width * .46F, 300.F, 360.F);
    m_state->scroll->setGeometry(visualRect({.x = bounds.x, .y = bounds.y, .width = width, .height = bounds.height}));
    m_state->preview = {.x = bounds.x + width + gap, .y = bounds.y, .width = bounds.width - width - gap, .height = bounds.height};
  } else {
    const float height = bounds.height * .6F;
    m_state->scroll->setGeometry({.x = bounds.x, .y = bounds.y, .width = bounds.width, .height = height});
    m_state->preview = {.x = bounds.x, .y = bounds.y + height + gap, .width = bounds.width, .height = util::max(0.F, bounds.height - height - gap)};
  }
}

Rect AnimationEditor::previewRect() const {
  return visualRect(m_state->preview);
}

void AnimationEditor::render(render::Renderer& renderer, const glacier::Theme& theme) {
  if (m_state->rtl != isRightToLeft()) {
    setGeometry(geometry());
  }

  Widget::render(renderer, theme);
}

void AnimationEditor::chooseSound(int index, const Json& cue) {
  if (editingOverlay() || !m_state->canEdit()) {
    return;
  }

  const auto initial = m_state->controller.beginSound(index, cue);
  if (!initial) {
    return;
  }

  if (!m_state->soundPicker) {
    m_state->soundPicker = std::make_unique<AudioPicker>();
    m_state->soundPicker->accepted.connect([this] {
      const auto& picker = *m_state->soundPicker;
      if (m_state->current() && m_state->controller.acceptSound(picker.audio(), picker.initialAudio())) {
        previewChanged.emit();
      }
    });

    m_state->soundPicker->rejected.connect([this] {
      m_state->controller.cancel();
    });
  }

  m_state->soundPicker->open(AudioCategory::Se, *initial);
}

glacier::Dialog* AnimationEditor::activeDialog() const {
  if (m_state->soundPicker && m_state->soundPicker->isOpen()) {
    return m_state->soundPicker.get();
  }

  if (m_state->imagePicker && m_state->imagePicker->isOpen()) {
    return m_state->imagePicker.get();
  }

  if (m_state->effectPicker && m_state->effectPicker->isOpen()) {
    return m_state->effectPicker.get();
  }

  if (m_state->framePicker && m_state->framePicker->isOpen()) {
    return m_state->framePicker.get();
  }

  return nullptr;
}

bool AnimationEditor::editingOverlay() const {
  return activeDialog() != nullptr || m_state->pending || (m_state->loaded && m_state->placement->isPopupVisible());
}

void AnimationEditor::closeOverlay() {
  if (auto* dialog = activeDialog()) {
    dialog->reject();
  }

  if (m_state->loaded) {
    m_state->placement->hidePopup();
  }

  m_state->pending = false;
  m_state->controller.cancel();
}

void AnimationEditor::pollPopups() {
  if (m_state->loaded && m_state->placement->isPopupVisible()) {
    m_state->placement->pollPopupEvents();
  }
}

void AnimationEditor::renderOverlay(render::Renderer& renderer, const glacier::Theme& theme) {
  if (auto* dialog = activeDialog()) {
    dialog->render(renderer, theme);
    return;
  }

  if (std::exchange(m_state->pending, false)) {
    m_state->placement->showPopup(renderer);
  }

  if (m_state->loaded && m_state->placement->isPopupVisible()) {
    m_state->placement->renderPopup(renderer, theme);
  }
}

bool AnimationEditor::handle(const render::InputEvent& event, Rect viewport) {
  using enum render::InputEventType;
  if (m_state->rtl != isRightToLeft()) {
    setGeometry(geometry());
  }

  m_state->pointer.update(event);
  if (auto* dialog = activeDialog()) {
    if (!m_state->current()) {
      dialog->reject();
    } else if (dialog == m_state->soundPicker.get()) {
      m_state->soundPicker->handle(event, viewport);
    } else if (dialog == m_state->imagePicker.get()) {
      m_state->imagePicker->handle(event);
    } else if (dialog == m_state->effectPicker.get()) {
      m_state->effectPicker->handle(event);
    } else {
      m_state->framePicker->handle(event);
    }

    return true;
  }

  if (!m_state->canEdit()) {
    return false;
  }

  auto* placement = m_state->placement;
  if (placement->isPopupVisible()) {
    placement->handlePopupEvent(event);
    return true;
  }

  if (m_state->pending) {
    if (event.type == KeyEscape) {
      m_state->pending = false;
    }

    return true;
  }

  if (m_state->scroll->handleScrollBarEvent(event)) {
    return true;
  }

  const auto pointer = m_state->pointer.position;
  const auto area = m_state->scroll->geometry();
  if ((event.type == MouseDown || event.type == MouseWheel) && (!viewport.contains(pointer) || !area.contains(pointer))) {
    return false;
  }

  const bool click = event.type == MouseDown && event.button == 1 && placement->geometry().contains(pointer);
  const bool activate = (event.type == KeyEnter || event.type == KeySpace) && placement->isFocused();
  if (placement->isEnabled() && (click || activate)) {
    for (auto* widget : glacier::FocusChain(*m_state->form).tabStops()) {
      widget->setFocused(widget == placement);
    }

    m_state->pending = true;
    return true;
  }

  if (event.type == MouseWheel) {
    if (m_state->scroll->maxScrollY() > 0) {
      return m_state->scroll->handleWheel(event.y, pointer);
    }

    for (auto* widget : glacier::FocusChain(*m_state->form).tabStops()) {
      if (auto* number = dynamic_cast<glacier::SpinBox*>(widget); number != nullptr && number->handleWheel(event.y, pointer)) {
        return true;
      }

      if (auto* angle = dynamic_cast<glacier::DoubleSpinBox*>(widget); angle != nullptr && angle->handleWheel(event.y, pointer)) {
        return true;
      }
    }
  }

  const bool handled = m_state->form->handleEvent(event);
  if (handled && event.type == KeyTab) {
    for (const auto* widget : glacier::FocusChain(*m_state->form).tabStops()) {
      if (widget->isFocused()) {
        const auto field = widget->geometry();
        const float delta = util::min(0.F, field.y - area.y) + util::max(0.F, field.bottom() - area.bottom());
        m_state->scroll->setScrollOffsetY(m_state->scroll->scrollOffsetY() + delta);
        break;
      }
    }
  }

  return handled;
}

} // namespace editor
