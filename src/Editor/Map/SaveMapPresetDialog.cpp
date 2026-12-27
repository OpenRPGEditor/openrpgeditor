#include "Editor/Map/SaveMapPresetDialog.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/Map/MapOperations.hpp"
#include "Editor/Map/SaveMapPresetDialog.ui.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/layout/SizePolicy.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/display/Label.hpp"

namespace editor {

SaveMapPresetDialog::SaveMapPresetDialog(MapPresetStore store)
: glacier::Dialog(glacier::tr("Save Map Preset"))
, m_store(std::move(store)) {
  setOpen(false);
  m_form = emplaceChild<glacier::JsonLayout>();
  FormBindings form(*m_form, "SaveMapPresetDialog");
  if (!form.load<glacier::generated::SAVE_MAP_PRESET_DIALOG>()) {
    return;
  }

  form.bind(m_name, "name");
  form.bind(m_description, "description");
  form.bind(m_status, "status");
  form.bind(m_details, "details");
  form.bind(m_preview, "preview");
  form.bind(m_buttonRow, "footer");
  form.bind(m_footer[0], "ok");
  form.bind(m_footer[1], "cancel");
  m_ready = form.valid();
  if (!m_ready) {
    return;
  }

  m_preview->setSizePolicy(glacier::SizePolicy::ignored());
  m_name->textChanged.connect([this](auto) {
    validate();
  });

  m_description->textChanged.connect([this](auto) {
    validate();
  });

  m_footer[0]->clicked.connect([this] {
    confirm();
  });

  m_footer[1]->clicked.connect([this] {
    reject();
  });

  finished.connect([this](glacier::DialogCode) {
    m_map = nullptr;
    m_png = {};
    m_image = {};
  });
}

bool SaveMapPresetDialog::open(const nlohmann::ordered_json& map, std::string name, bool mz, std::vector<uint8_t> png) {
  if (!m_ready || isOpen() || !MapOperations::valid(map)) {
    return false;
  }

  m_image = MapPresetStore::preview(png);
  if (m_image.isNull()) {
    return false;
  }

  m_png = std::move(png);
  m_map = map;
  m_mz = mz;
  m_form->handleEvent({.type = glacier::render::InputEventType::FocusLost});
  m_name->setText(std::move(name));
  m_name->setFocused(true);
  m_description->setText({});
  m_details->setText(glacier::trFormat("{}  •  {} × {}  •  Tileset {}", mz ? "MZ" : "MV", map["width"].get<int>(), map["height"].get<int>(), map["tilesetId"].get<int>()));
  validate();
  setOpen(true);
  return true;
}

void SaveMapPresetDialog::validate() {
  const bool name = MapPresetStore::validName(m_name->text());
  const bool description = MapPresetStore::validDescription(m_description->text());
  m_footer[0]->setEnabled(name && description);
  m_status->setText(!name          ? glacier::tr("Enter a short preset name.")
                    : !description ? glacier::tr("Use a shorter, single-line description.")
                                   : glacier::tr("Available to all projects on this computer."));
}

void SaveMapPresetDialog::confirm() {
  if (!m_footer[0]->isEnabled()) {
    return;
  }

  if (!m_store.save(m_map, m_name->text(), m_description->text(), m_mz, m_png)) {
    m_status->setText(glacier::tr("Could not save the preset. Check the configuration folder."));
    return;
  }

  accept();
}

void SaveMapPresetDialog::layout(glacier::Rect area) {
  if (!isOpen()) {
    return;
  }

  layoutIn(area, {630, 524});
  placeControls();
}

void SaveMapPresetDialog::placeControls() {
  m_rtl = isRightToLeft();
  m_form->setGeometry(contentsRect().inset({.left = 14, .top = 14, .right = 14, .bottom = 6}));
  m_box.layout(m_buttonRow->geometry(), m_footer);
}

void SaveMapPresetDialog::handle(const glacier::render::InputEvent& event, glacier::Rect area) {
  using enum glacier::render::InputEventType;
  if (!isOpen()) {
    return;
  }

  if (handleMove(event, area)) {
    placeControls();
    return;
  }

  if (m_rtl != isRightToLeft()) {
    placeControls();
  }

  if (event.type == KeyEscape) {
    reject();
    return;
  }

  if (!m_form->handleEvent(event) && event.type == KeyEnter) {
    confirm();
  }
}

void SaveMapPresetDialog::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isOpen()) {
    return;
  }

  if (m_rtl != isRightToLeft()) {
    placeControls();
  }

  renderer.drawRectFilled(renderer.currentClipRect(), glacier::Color::fromHex(0, .38f));
  glacier::Dialog::render(renderer, theme);
  const glacier::Rect box = m_preview->geometry();
  if (box.width <= 0 || box.height <= 0) {
    return;
  }

  const auto size = m_image.fittedSize({box.width, box.height});
  renderer.drawImage({box.x + (box.width - size.width) * .5f, box.y + (box.height - size.height) * .5f, size.width, size.height}, m_image);
}
} // namespace editor
