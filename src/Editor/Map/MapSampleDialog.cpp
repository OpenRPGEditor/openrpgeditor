#include "Editor/Map/MapSampleDialog.hpp"
#include "Database/DatabaseFiles.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/Map/MapOperations.hpp"
#include "Editor/Map/MapSampleDialog.ui.hpp"
#include "Editor/Map/MapSampleNames.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/layout/SizePolicy.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/display/Label.hpp"
#include <algorithm>
#include <charconv>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <string_view>
#include <system_error>
#include <utility>

namespace editor {
namespace fs = std::filesystem;

namespace {
std::string displayName(const fs::path& path) {
  const auto text = path.stem().u8string();
  return {text.begin(), text.end()};
}

int sampleId(const fs::path& file) {
  const auto stem = displayName(file);
  std::string_view digits(stem);
  if (!digits.starts_with("Map")) {
    return 0;
  }

  digits.remove_prefix(3);
  int number{};
  const auto* end = std::to_address(digits.end());
  const auto parsed = std::from_chars(std::to_address(digits.begin()), end, number);
  if (parsed.ec != std::errc{} || parsed.ptr != end || number <= 0 || file.filename() != rpgm::files::mapName(number)) {
    return 0;
  }

  return number;
}

std::vector<fs::path> samples(const fs::path& directory) {
  std::error_code error;
  if (!fs::is_directory(directory, error)) {
    return {};
  }

  // A project data folder belongs to its loaded database, never to the sample importer.
  for (const auto marker : {rpgm::files::MAP_INFOS, rpgm::files::SYSTEM}) {
    if (fs::exists(rpgm::files::dataFile(directory, marker), error) || error) {
      return {};
    }
  }

  std::vector<fs::path> files;
  for (fs::directory_iterator entry(directory, error); !error && entry != fs::directory_iterator{}; entry.increment(error)) {
    const auto& file = entry->path();
    if (file.extension() == ".json" && fs::is_regular_file(entry->symlink_status(error)) && sampleId(file) > 0) {
      files.push_back(file);
    }
  }

  // Canonical names have a common prefix and suffix. Order longer IDs after shorter ones.
  std::ranges::sort(files, [](const fs::path& left, const fs::path& right) {
    const auto width = left.native().size();
    return width == right.native().size() ? left < right : width < right.native().size();
  });
  return files;
}
} // namespace

MapSampleDialog::MapSampleDialog(MapPresetStore store)
: glacier::Dialog(glacier::tr("Load Map Preset"))
, m_store(std::move(store)) {
  setOpen(false);
  m_form = emplaceChild<glacier::JsonLayout>();
  FormBindings bindings(*m_form, "MapSampleDialog");
  if (!bindings.load<glacier::generated::MAP_SAMPLE_DIALOG>()) {
    return;
  }

  bindings.bind(m_list, "maps");
  bindings.bind(m_preview, "preview");
  bindings.bind(m_buttonRow, "footer");
  bindings.bind(m_caption, "caption");
  bindings.bind(m_browse, "browse");
  bindings.bind(m_library, "library");
  bindings.bind(m_names, "names");
  bindings.bind(m_description, "description");
  bindings.bind(m_footer[0], "ok");
  bindings.bind(m_footer[1], "cancel");
  m_ready = bindings.valid();
  if (!m_ready) {
    return;
  }

  m_list->setSizePolicy(glacier::SizePolicy::ignored());
  m_preview->setSizePolicy(glacier::SizePolicy::ignored());
  m_description->textChanged.connect([this](std::string_view text) {
    m_description->setVisible(!text.empty());
  });

  m_list->rowSelected.connect([this](int row) {
    select(row);
  });

  m_library->clicked.connect([this] {
    browse({});
  });

  m_browse->clicked.connect([this] {
    m_request = Browse::Folder;
  });

  m_names->clicked.connect([this] {
    m_request = Browse::Names;
  });

  m_picker.accepted.connect([this] {
    if (!m_selectingNames) {
      browse(m_picker.selectedPath());
    } else if (!loadSampleNames(m_picker.selectedPath())) {
      m_description->setText(glacier::tr("This name index does not match the sample maps."));
    }
  });

  m_footer[0]->clicked.connect([this] {
    confirm();
  });

  m_footer[1]->clicked.connect([this] {
    reject();
  });
}

void MapSampleDialog::open(const fs::path& makerRoot) {
  if (!m_ready) {
    return;
  }

  m_request = Browse::None;
  setOpen(true);
  browse(makerRoot);
}

void MapSampleDialog::browse(const fs::path& root) {
  m_pointer = {};
  m_form->handleEvent({.type = glacier::render::InputEventType::FocusLost});
  m_list->clear();
  m_files.clear();
  m_entries.clear();
  m_showingLibrary = root.empty();
  m_library->setEnabled(!m_showingLibrary);
  setTitle(root.empty() ? glacier::tr("Load Map Preset") : glacier::tr("Import Sample Map"));
  if (root.empty()) {
    m_entries = m_store.entries();
    for (const auto& preset : m_entries) {
      m_list->addItem(preset.name);
    }
  } else {
    m_folder = root;
    for (const auto& directory : {root / "samplemaps", root / "resources" / "maps", root / "maps", root}) {
      m_files = samples(directory);
      if (!m_files.empty()) {
        m_folder = directory;
        break;
      }
    }
  }

  for (const auto& file : m_files) {
    m_list->addItem(displayName(file));
  }

  m_names->setVisible(!m_files.empty());
  if (!m_files.empty()) {
    const auto sibling = m_folder.parent_path() / "qml";
    std::error_code ec;
    if (!loadSampleNames(m_folder / "Dialog_MapLoader.qml") && fs::is_directory(fs::symlink_status(sibling, ec)) && fs::is_directory(fs::symlink_status(sibling / "Map", ec))) {
      (void)loadSampleNames(sibling / "Map/Dialog_MapLoader.qml");
    }
  }

  if (m_list->count() == 0) {
    select(-1);
    m_browse->setFocused(true);
  } else {
    m_list->setCurrentRow(0);
    m_list->setFocused(true);
  }
}

bool MapSampleDialog::loadSampleNames(const fs::path& index) {
  if (m_files.empty()) {
    return false;
  }

  const auto rows = MapSampleNames::read(index);
  if (rows.empty()) {
    return false;
  }

  // The number in MapNNN is the one-based key. Missing files must not shift
  // all later labels, and a short index must not partially relabel the list.
  std::vector<std::string> labels;
  for (const auto& path : m_files) {
    const int number = sampleId(path);
    if (number == 0 || std::cmp_greater(number, rows.size())) {
      return false;
    }

    const auto& row = rows.at(static_cast<std::size_t>(number - 1));
    labels.push_back((row.child ? "    " : "") + row.label);
  }

  for (int row = 0; row < int(labels.size()); ++row) {
    m_list->setCellText(row, 0, std::move(labels[row]));
  }

  if (m_selected) {
    m_caption->setText(glacier::trFormat("{} ({} × {})", name(), map()["width"].get<int>(), map()["height"].get<int>()));
  }

  m_description->setText({});
  return true;
}

void MapSampleDialog::select(int row) {
  m_image = {};
  m_selected.reset();
  m_preset.reset();
  m_description->setText({});
  m_description->setToolTip({});
  m_preview->setText({});
  m_footer[0]->setEnabled(false);
  if (m_showingLibrary) {
    if (row < 0 || row >= int(m_entries.size())) {
      m_caption->setText(glacier::tr("No saved presets. Save a map or browse for samples."));
      return;
    }

    const auto& preset = m_entries[row];
    m_preset = m_store.load(preset);
    if (!m_preset) {
      m_caption->setText(glacier::tr("This preset is damaged or has changed."));
      return;
    }

    m_image = m_preset->preview;
    m_caption->setText(glacier::trFormat("{}  •  {} × {}  •  Tileset {}", preset.mz ? "MZ" : "MV", preset.width, preset.height, preset.tilesetId));
    m_description->setText(preset.description);
    m_description->setToolTip(preset.description);
    m_footer[0]->setEnabled(true);
    return;
  }

  if (row < 0 || row >= static_cast<int>(m_files.size())) {
    m_caption->setText(glacier::tr("Choose a folder of sample maps."));
    return;
  }

  const auto& file = m_files[row];
  auto input = rpgm::DatabaseDocuments::read(file);
  if (!input || !MapOperations::valid(input->value())) {
    m_caption->setText(glacier::tr("Invalid sample map."));
    return;
  }

  m_selected = std::move(input);
  m_footer[0]->setEnabled(true);
  m_caption->setText(glacier::trFormat("{} ({} × {})", name(), map()["width"].get<int>(), map()["height"].get<int>()));
  auto image = file;
  image.replace_extension(".png");
  std::error_code ec;
  if (fs::is_regular_file(fs::symlink_status(image, ec))) {
    m_image = glacier::Image::loadPNG(image.string());
  }

  if (m_image.isNull()) {
    m_preview->setText(glacier::tr("No preview available."));
  }
}

const nlohmann::ordered_json& MapSampleDialog::map() const {
  static const nlohmann::ordered_json empty;
  if (m_preset) {
    return m_preset->map;
  }

  return m_selected ? m_selected->value() : empty;
}

std::string MapSampleDialog::name() const {
  if (m_preset) {
    return std::string(m_list->currentText());
  }

  if (!m_selected) {
    return {};
  }

  if (map().contains("displayName") && !map()["displayName"].get_ref<const std::string&>().empty()) {
    return map()["displayName"].get<std::string>();
  }

  auto label = m_list->currentText();
  if (label.starts_with("    ")) {
    label.remove_prefix(4);
  }

  return std::string(label);
}

void MapSampleDialog::confirm() {
  if (m_selected || m_preset) {
    accept();
  }
}

void MapSampleDialog::layout(glacier::Rect area) {
  if (!isOpen()) {
    return;
  }

  layoutIn(area, {670, 536});
  placeControls();
}

void MapSampleDialog::placeControls() {
  if (m_rtl != isRightToLeft()) {
    m_rtl = isRightToLeft();
    m_pointer = {};
    m_list->handleScrollBarEvent({.type = glacier::render::InputEventType::FocusLost});
    m_list->clearHover();
  }

  m_picker.setLayoutDirection(layoutDirection());
  m_form->setGeometry(contentsRect().inset({.left = 10, .top = 8, .right = 10, .bottom = 4}));
  m_box.layout(m_buttonRow->geometry(), m_footer, {m_library, m_browse, m_names});
}

void MapSampleDialog::handle(const glacier::render::InputEvent& event, glacier::Rect area, glacier::render::RenderWindow* owner) {
  using enum glacier::render::InputEventType;
  if (!isOpen()) {
    return;
  }

  if (m_picker.isOpen()) {
    m_pointer = {};
    m_picker.handle(event, area);
    return;
  }

  if (handleMove(event, area)) {
    placeControls();
    m_pointer = {};
    return;
  }

  if (m_rtl != isRightToLeft()) {
    placeControls();
  }

  if (event.type == KeyEscape) {
    reject();
    return;
  }

  m_pointer.update(event);
  if (event.type == MouseMove || event.type == FocusLost || event.type == MouseLeave) {
    m_list->handleMouseMove(m_pointer.position);
  }

  if (m_list->handleScrollBarEvent(event)) {
    return;
  }

  if (event.type == MouseWheel && m_list->handleWheel(event.y, m_pointer.position)) {
    return;
  }

  const glacier::Vec2 point{event.x, event.y};
  if (event.type == MouseDown && event.button == 1 && m_list->geometry().contains(point)) {
    glacier::FocusChain(*m_form).handleEvent(event);
    if (m_list->handleClick(point, event.clicks) && event.clicks == 2) {
      confirm();
    }

    return;
  }

  if (!m_form->handleEvent(event) && event.type == KeyEnter) {
    confirm();
  }

  openPicker(owner);
}

void MapSampleDialog::openPicker(glacier::render::RenderWindow* owner) {
  if (const auto pending = std::exchange(m_request, Browse::None); pending != Browse::None) {
    std::error_code ec;
    m_selectingNames = pending == Browse::Names;
    glacier::FileDialog::Options options;
    options.mode = m_selectingNames ? glacier::FileDialog::Mode::OpenFile : glacier::FileDialog::Mode::Directory;
    options.title = m_selectingNames ? glacier::tr("Choose a sample name index") : glacier::tr("Choose a sample folder");
    if (fs::is_directory(m_folder, ec)) {
      options.directory = m_folder;
    }

    if (m_selectingNames) {
      options.filters = {{glacier::tr("Sample names"), "*.qml"}};
    }

    m_picker.open(std::move(options), owner);
  }
}

void MapSampleDialog::render(glacier::render::Renderer& renderer, const glacier::Theme& theme) {
  if (!isOpen()) {
    return;
  }

  if (m_rtl != isRightToLeft()) {
    placeControls();
  }

  m_picker.poll();
  renderer.drawRectFilled(renderer.currentClipRect(), glacier::Color::fromHex(0, .38f));
  glacier::Dialog::render(renderer, theme);
  if (!m_image.isNull() && m_preview->geometry().width > 0 && m_preview->geometry().height > 0) {
    const glacier::Rect box = m_preview->geometry();
    const auto size = m_image.fittedSize({box.width, box.height});
    renderer.drawImage({box.x + (box.width - size.width) * .5f, box.y + (box.height - size.height) * .5f, size.width, size.height}, m_image);
  }

  if (m_picker.isOpen()) {
    m_picker.render(renderer, theme);
  }
}
} // namespace editor
