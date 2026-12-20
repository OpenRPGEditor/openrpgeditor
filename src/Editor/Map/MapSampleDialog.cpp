#include "Editor/Map/MapSampleDialog.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/Map/MapOperations.hpp"
#include "Editor/Map/MapSampleDialog.ui.hpp"

namespace editor {
using namespace glacier;
namespace fs = std::filesystem;
namespace {
std::string displayName(const fs::path& path) {
  const auto text = path.stem().u8string();
  return {text.begin(), text.end()};
}

std::vector<fs::path> samples(const fs::path& directory) {
  std::vector<fs::path> files;
  std::error_code ec;
  // A project data folder belongs to its loaded database, never to the sample importer.
  if (!fs::is_directory(directory, ec) || fs::exists(directory / "MapInfos.json", ec) || ec || fs::exists(directory / "System.json", ec) || ec)
    return files;
  for (fs::directory_iterator it(directory, ec); !ec && it != fs::directory_iterator{}; it.increment(ec)) {
    const auto& file = it->path();
    if (file.extension() != ".json" || !fs::is_regular_file(it->symlink_status(ec)))
      continue;
    const auto stem = displayName(file);
    if (stem.size() == 6 && stem.starts_with("Map") && stem.find_first_not_of("0123456789", 3) == std::string::npos)
      files.push_back(file);
  }
  std::ranges::sort(files);
  return files;
}
} // namespace

MapSampleDialog::MapSampleDialog(MapPresetStore store)
: Dialog(tr("Load Map Preset"))
, m_store(std::move(store)) {
  setOpen(false);
  m_form = emplaceChild<JsonLayout>();
  FormBindings bindings(*m_form, "MapSampleDialog");
  if (!bindings.load<generated::MapSampleDialog>())
    return;
  bindings.bind(m_list, "maps");
  bindings.bind(m_preview, "preview");
  bindings.bind(m_caption, "caption");
  bindings.bind(m_browse, "browse");
  bindings.bind(m_library, "library");
  bindings.bind(m_description, "description");
  bindings.bind(m_footer[0], "ok");
  bindings.bind(m_footer[1], "cancel");
  m_ready = bindings.valid();
  if (!m_ready)
    return;
  m_list->rowSelected.connect([this](int row) { select(row); });
  m_library->clicked.connect([this] { browse({}); });
  m_browse->clicked.connect([this] { m_chooseFolder = true; });
  m_picker.accepted.connect([this] { browse(m_picker.selectedPath()); });
  m_footer[0]->clicked.connect([this] { confirm(); });
  m_footer[1]->clicked.connect([this] { reject(); });
}

void MapSampleDialog::open(const fs::path& makerRoot) {
  if (!m_ready)
    return;
  m_chooseFolder = false;
  setOpen(true);
  browse(makerRoot);
}

void MapSampleDialog::browse(const fs::path& root) {
  m_form->handleEvent({.type = render::InputEventType::FocusLost});
  m_list->clear();
  m_files.clear();
  m_entries.clear();
  m_library->setEnabled(!root.empty());
  setTitle(root.empty() ? tr("Load Map Preset") : tr("Import Sample Map"));
  if (root.empty()) {
    m_entries = m_store.entries();
    for (const auto& preset : m_entries)
      m_list->addItem(preset.name);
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
  for (const auto& file : m_files)
    m_list->addItem(displayName(file));
  if (m_list->count() == 0) {
    select(-1);
    m_browse->setFocused(true);
  } else {
    m_list->setCurrentRow(0);
    m_list->setFocused(true);
  }
}

void MapSampleDialog::select(int row) {
  m_image = {};
  m_selected.reset();
  m_preset.reset();
  m_description->setText({});
  m_description->setToolTip({});
  m_preview->setText({});
  m_footer[0]->setEnabled(false);
  if (!m_library->isEnabled()) {
    if (row < 0 || row >= int(m_entries.size())) {
      m_caption->setText(tr("No saved presets. Save a map or browse for samples."));
      return;
    }
    const auto& preset = m_entries[row];
    m_preset = m_store.load(preset);
    if (!m_preset) {
      m_caption->setText(tr("This preset is damaged or has changed."));
      return;
    }
    m_image = m_preset->preview;
    m_caption->setText(trFormat("{}  •  {} × {}  •  Tileset {}", preset.mz ? "MZ" : "MV", preset.width, preset.height, preset.tilesetId));
    m_description->setText(preset.description);
    m_description->setToolTip(preset.description);
    m_footer[0]->setEnabled(true);
    return;
  }
  if (row < 0 || row >= static_cast<int>(m_files.size())) {
    m_caption->setText(tr("Choose a folder of sample maps."));
    return;
  }
  const auto& file = m_files[row];
  auto input = rpgm::DatabaseDocuments::read(file);
  if (!input || !MapOperations::valid(input->value())) {
    m_caption->setText(tr("Invalid sample map."));
    return;
  }
  m_selected = std::move(input);
  m_footer[0]->setEnabled(true);
  m_caption->setText(trFormat("{} ({} × {})", name(), map()["width"].get<int>(), map()["height"].get<int>()));
  auto image = file;
  image.replace_extension(".png");
  std::error_code ec;
  if (fs::is_regular_file(fs::symlink_status(image, ec)))
    m_image = Image::loadPNG(image.string());
  if (m_image.isNull())
    m_preview->setText(tr("No preview available."));
}

const nlohmann::ordered_json& MapSampleDialog::map() const {
  static const nlohmann::ordered_json empty;
  if (m_preset)
    return m_preset->map;
  return m_selected ? m_selected->value() : empty;
}

std::string MapSampleDialog::name() const {
  if (m_preset)
    return std::string(m_list->currentText());
  if (!m_selected)
    return {};
  if (map().contains("displayName") && !map()["displayName"].get_ref<const std::string&>().empty())
    return map()["displayName"].get<std::string>();
  return std::string(m_list->currentText());
}

void MapSampleDialog::confirm() {
  if (m_selected || m_preset)
    accept();
}

void MapSampleDialog::layout(Rect area) {
  if (!isOpen())
    return;
  layoutIn(area, {670, 536});
  const auto bounds = geometry();
  m_form->setGeometry(bounds);
  m_box.layout({bounds.x + 10, bounds.bottom() - 44, bounds.width - 20, 40}, m_footer, {m_library, m_browse});
}

void MapSampleDialog::handle(const render::InputEvent& event, Rect area) {
  using enum render::InputEventType;
  if (!isOpen())
    return;
  if (m_picker.isOpen()) {
    m_picker.handle(event, area);
    return;
  }
  if (handleMove(event, area))
    return;
  if (event.type == KeyEscape) {
    reject();
    return;
  }
  if (event.type == MouseMove) {
    m_pointer = {event.x, event.y};
    m_list->handleMouseMove(m_pointer);
  }
  if (m_list->handleScrollBarEvent(event))
    return;
  if (event.type == MouseWheel && m_list->handleWheel(event.y, m_pointer))
    return;
  const Vec2 point{event.x, event.y};
  if (event.type == MouseDown && event.button == 1 && m_list->geometry().contains(point)) {
    FocusChain(*m_form).handleEvent(event);
    if (m_list->handleClick(point, event.clicks) && event.clicks == 2)
      confirm();
    return;
  }
  if (!m_form->handleEvent(event) && event.type == KeyEnter)
    confirm();
}

void MapSampleDialog::render(render::Renderer& renderer, const Theme& theme) {
  if (!isOpen())
    return;
  if (std::exchange(m_chooseFolder, false)) {
    std::error_code ec;
    m_picker.open({.mode = FileDialog::Mode::Directory, .title = tr("Choose a sample folder"), .directory = fs::is_directory(m_folder, ec) ? m_folder : fs::path{}}, &renderer.window());
  }
  m_picker.poll();
  renderer.drawRectFilled(renderer.currentClipRect(), Color::fromHex(0, .38f));
  Dialog::render(renderer, theme);
  if (!m_image.isNull()) {
    const Rect box = m_preview->geometry();
    const auto size = m_image.fittedSize({box.width, box.height});
    renderer.drawImage({box.x + (box.width - size.width) * .5f, box.y + (box.height - size.height) * .5f, size.width, size.height}, m_image);
  }
  if (m_picker.isOpen())
    m_picker.render(renderer, theme);
}
} // namespace editor
