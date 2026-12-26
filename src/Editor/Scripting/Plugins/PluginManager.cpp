#if !ORE_COMPILE_LAYOUTS
#include "glacier/core/Resource.hpp"
#endif

#include "Editor/Scripting/Plugins/PluginManager.hpp"
#include "Editor/Scripting/Plugins/PluginPaths.hpp"
#if ORE_LIVE_LAYOUTS
#include "Editor/App/LiveLayouts.hpp"
#endif
#include "Editor/App/ViewInput.hpp"
#include "Utils/AtomicFile.hpp"
#if ORE_COMPILE_LAYOUTS
#include "Editor/Scripting/Plugins/PluginManager.ui.hpp"
#endif

#include <algorithm>
#include <chrono>
#include <fstream>
#include <map>
#include <ranges>
#include <set>

namespace editor {
namespace {
namespace fs = std::filesystem;
using Json = nlohmann::ordered_json;
constexpr std::array KEYS{"name", "author", "email", "license", "version"};

Json readManifest(const fs::path& path) {
  std::error_code ec;
  if (fs::is_symlink(path, ec) || !fs::is_regular_file(path, ec) || fs::file_size(path, ec) > 1024 * 1024 || ec) {
    return nullptr;
  }

  std::ifstream file(path, std::ios::binary);
  if (!file) {
    return nullptr;
  }

  auto json = Json::parse(file, nullptr, false);
  return json.is_object() ? json : Json(nullptr);
}

bool writeManifest(const fs::path& directory, const Json& original, const Json& edited) {
  std::error_code ec;
  if (fs::is_symlink(directory, ec) || ec) {
    return false;
  }

  const auto file = directory / "meta.json";
  const auto bytes = edited.dump(2, ' ', false, Json::error_handler_t::replace) + '\n';
  rpgm::AtomicFile output(file);
  return Json::parse(bytes, nullptr, false) == edited && readManifest(file) == original && output.stage(bytes) && readManifest(file) == original && output.commit();
}

// Settings keys are ASCII, even for identifiers containing INI punctuation.
std::string enabledKey(std::string_view identifier) {
  std::string key = "enabled/";
  for (unsigned char c : identifier) {
    key += std::format("{:02x}", c);
  }

  return key;
}

std::string field(const Json& json, const char* key) {
  const auto it = json.find(key);
  return it != json.end() && it->is_string() ? it->get<std::string>() : std::string{};
}
} // namespace

PluginManager::PluginManager(const Path& settingsDirectory) {
  if (!settingsDirectory.empty()) {
    m_settings.setConfigDirectory(settingsDirectory);
  }

  m_form = emplaceChild<glacier::JsonLayout>();
  auto& factory = m_form->factory();
  factory.registerType<glacier::TableView>("PluginTable");
  factory.registerType<glacier::TabWidget>("Sections");
  factory.registerType<glacier::ScriptEditor>("DescriptionEditor");
  glacier::DiagnosticBag diagnostics;
#if ORE_COMPILE_LAYOUTS
  if (!m_form->load(glacier::generated::PLUGIN_MANAGER, diagnostics)) {
    return;
  }
#else
  auto data = glacier::Resource::read(":/assets/layouts/PluginManager.json");
  if (!data || !m_form->load(std::string_view(reinterpret_cast<const char*>(data->data()), data->size()), diagnostics)) {
    return;
  }
#endif
#if ORE_LIVE_LAYOUTS
  LiveLayouts::track(*m_form, "PluginManager");
#endif
  m_list = dynamic_cast<glacier::TableView*>(m_form->widget("plugins"));
  m_details = dynamic_cast<glacier::TableView*>(m_form->widget("details"));
  m_tabs = dynamic_cast<glacier::TabWidget*>(m_form->widget("sections"));
  m_enabled = dynamic_cast<glacier::CheckBox*>(m_form->widget("enabled"));
  m_description = dynamic_cast<glacier::ScriptEditor*>(m_form->widget("description"));
  if (!m_list || !m_details || !m_tabs || !m_enabled || !m_description) {
    return;
  }

  for (auto* key : KEYS) {
    auto* input = dynamic_cast<glacier::LineEdit*>(m_form->widget(key));
    if (!input) {
      return;
    }

    input->textChanged.connect([this, key](std::string_view text) {
      change(key, text);
    });
  }

  m_description->textChanged.connect([this](std::string_view text) {
    change("description", text);
  });

  m_enabled->toggled.connect([this](bool enabled) {
    if (auto* item = selected(); item && !m_loading && m_enabled->isEnabled()) {
      item->enabled = enabled;
      updateRow();
    }
  });

  for (int i = 0; i < 4; ++i) {
    m_tabs->addTab("");
  }

  m_tabs->currentChanged.connect([this](int) {
    details();
  });

  m_list->rowSelected.connect([this](int) {
    if (!m_loading) {
      select();
    }
  });

  m_details->rowSelected.connect([this](int row) {
    if (row >= 0) {
      message(std::string(m_details->cellText(row, m_details->columnCount() - 1)));
    }
  });

  m_form->action.connect([this](const glacier::JsonLayoutEvent& event) {
    if (event.id == "reload") {
      discover(m_project, m_user);
    }

    if (event.id == "open" && selected()) {
      const auto path = selected()->installation / "meta.json";
      openRequested.emit(path);
    }

    if (event.id == "load") {
      load();
    }
  });

  for (auto*& button : m_buttons) {
    button = emplaceChild<glacier::PushButton>();
  }

  m_buttons[0]->setObjectName("ok");
  m_buttons[1]->setObjectName("cancel");
  m_buttons[2]->setObjectName("apply");
  m_buttons[0]->clicked.connect([this] {
    if (save()) {
      closeRequested.emit();
    }
  });

  m_buttons[1]->clicked.connect([this] {
    cancel();
  });

  m_buttons[2]->clicked.connect([this] {
    save();
  });

  m_translation = glacier::translations().changed.connectScoped([this] {
    translate();
  });

  m_ready = true;
  translate();
  select();
}

void PluginManager::translate() {
  m_list->setHeaders({glacier::tr("Name"), glacier::tr("Version"), glacier::tr("Status")});
  m_tabs->setTabText(0, glacier::tr("Status"));
  m_tabs->setTabText(1, glacier::tr("Dependencies"));
  m_tabs->setTabText(2, glacier::tr("Files"));
  m_tabs->setTabText(3, glacier::tr("Log"));
  m_buttons[0]->setText(glacier::tr("OK"));
  m_buttons[1]->setText(glacier::tr("Cancel"));
  m_buttons[2]->setText(glacier::tr("Apply"));
  details();
}

void PluginManager::setLoader(Loader loader, Unloader unloader) {
  m_unloader = std::move(unloader);
  m_loader = std::move(loader);
  if (m_ready) {
    updateRow();
  }
}

bool PluginManager::modified() const {
  return std::ranges::any_of(m_entries, &Entry::modified);
}

void PluginManager::message(std::string text) {
  m_form->setValue("status", text);
}

void PluginManager::discover(const Path& projectPlugins, const Path& userPlugins) {
  if (!m_ready) {
    return;
  }

  if (modified()) {
    message(glacier::tr("Apply or cancel the pending changes before reloading."));
    return;
  }

  m_project = projectPlugins;
  m_user = userPlugins;
  reload();
}

PluginManager::Entry* PluginManager::selected() {
  const auto row = m_list->selectedRow();
  return row >= 0 && row < int(m_entries.size()) ? &m_entries[row] : nullptr;
}

void PluginManager::startInstalled(const Path& explicitPlugin) {
  if (!m_ready || !m_loader || m_started || modified()) {
    return;
  }

  m_started = true;
  m_explicitPlugin = explicitPlugin;
  m_user = ore::script::PluginPaths::user();
  reload(true);
}

bool PluginManager::requestedExplicitly(const Entry& item) const {
  if (m_explicitPlugin.empty()) {
    return false;
  }

  std::error_code ec;
  return fs::equivalent(m_explicitPlugin, item.directory, ec) || fs::equivalent(m_explicitPlugin, item.directory / "meta.json", ec) ||
         fs::equivalent(m_explicitPlugin, item.directory / "src" / (item.info.mainScript + ".as"), ec);
}

void PluginManager::reload(bool apply) {
  const auto previous = selected() ? selected()->directory : Path{};
  m_loading = true;
  m_entries.clear();
  m_list->clearRows();
  m_settings.load();
  std::map<std::string, int> counts;
  std::map<std::string, int> installedCounts;
  const auto add = [&](Path directory, Json json, bool builtin) {
    Entry item;
    item.directory = std::move(directory);
    item.builtin = builtin;
    item.draft = item.original = std::move(json);
    auto parsed = PluginInfo::parse(item.original, item.error);
    if (parsed) {
      item.info = std::move(*parsed);
      const auto& main = item.info.mainScript;
      if (main.empty() || main == "." || main == ".." || main.find_first_of("/\\:") != std::string::npos || main.contains('\0')) {
        item.error = glacier::tr("Invalid main script name.");
      }

      if (item.error.empty()) {
        ++counts[item.info.identifier];
        item.enabled = item.initialEnabled = builtin || m_settings.settings().value(enabledKey(item.info.identifier)) != "false";
      }
    } else {
      item.info.name = item.directory.filename().string();
    }

    m_entries.push_back(std::move(item));
  };

  if (const auto bytes = glacier::Resource::read(":/assets/plugins/ore.core/meta.json")) {
    add(":/assets/plugins/ore.core", Json::parse(bytes->begin(), bytes->end(), nullptr, false), true);
  }

  std::set<Path> scanned;
  // Keep the installation path even when the same directory is visible through the project.
  auto roots = ore::script::PluginPaths::search({}, m_user);
  roots.push_back(m_project);
  for (const auto& root : roots) {
    if (root.empty()) {
      continue;
    }

    const bool trusted = ore::script::PluginPaths::installed(root);
    std::error_code ec;
    for (fs::directory_iterator it(root, ec); !ec && it != fs::directory_iterator{}; it.increment(ec)) {
      std::error_code error;
      if (!it->is_directory(error) || (it->is_symlink(error) && !trusted)) {
        continue;
      }

      const auto folder = fs::canonical(it->path(), error);
      if (error || !scanned.insert(folder).second || !fs::exists(folder / "meta.json", error)) {
        continue;
      }

      add(folder, readManifest(folder / "meta.json"), false);
      auto& item = m_entries.back();
      item.installation = it->path();
      item.installed = trusted;
      if (item.installed && item.error.empty()) {
        ++installedCounts[item.info.identifier];
      }
    }
  }

  std::vector<PluginCandidate> candidates;
  std::vector<PluginCandidate> installed;
  for (auto& item : m_entries) {
    const auto duplicates = item.installed ? installedCounts[item.info.identifier] : counts[item.info.identifier];
    if (item.error.empty() && !item.builtin && (duplicates > 1 || item.info.identifier == CORE_LIBRARY_IDENTIFIER)) {
      item.error = glacier::tr("Duplicate plugin identifier.");
    }

    if (item.error.empty()) {
      candidates.push_back({&item.info, item.enabled});
      if (item.installed || item.builtin) {
        installed.push_back(candidates.back());
      }
    }
  }

  // Project manifests can be previewed manually, but may never supply an installed dependency.
  auto resolved = resolvePlugins(installed);
  if (installed.size() != candidates.size()) {
    auto all = resolvePlugins(candidates);
    for (const auto& id : all.loadOrder) {
      if (!resolved.plugins.contains(id)) {
        resolved.loadOrder.push_back(id);
      }
    }

    resolved.plugins.merge(all.plugins);
  }

  std::map<std::string, size_t> order;
  for (size_t i = 0; i < resolved.loadOrder.size(); ++i) {
    order[resolved.loadOrder[i]] = i;
  }

  for (auto& item : m_entries) {
    if (item.error.empty()) {
      item.resolution = resolved.plugins[item.info.identifier];
    } else {
      item.resolution.status = PluginStatus::InvalidManifest;
      item.resolution.detail = item.error;
    }
  }

  std::ranges::sort(m_entries, {}, [&](const Entry& item) {
    auto it = order.find(item.info.identifier);
    return std::pair{it == order.end() || !item.error.empty() ? order.size() : it->second, item.info.name};
  });

  synchronize(apply);
  int row = 0;
  for (const auto& item : m_entries) {
    if (item.directory == previous) {
      row = m_list->rowCount();
    }

    m_list->addRow({item.info.name, item.info.version.toString(), glacier::tr(toString(item.resolution.status))});
  }

  if (!m_entries.empty()) {
    m_list->setSelectedRow(row);
  }

  m_loading = false;
  select();
}

void PluginManager::synchronize(bool apply) {
  // Entries are already in dependency order. Carry failures through required links, including libraries.
  std::set<std::string> failed;
  std::set<Path> wanted;
  for (auto& item : m_entries) {
    if (item.resolution.status != PluginStatus::Ready) {
      continue;
    }

    const auto dependency = std::ranges::find_if(item.resolution.links, [&](const PluginLink& link) {
      return !link.optional && failed.contains(link.identifier);
    });

    if (dependency != item.resolution.links.end()) {
      item.resolution.status = PluginStatus::Blocked;
      item.resolution.detail = glacier::trFormat("Could not load dependency {}.", dependency->identifier);
    } else if (item.info.type == PluginInfo::Type::Plugin && !item.builtin) {
      wanted.insert(item.installation);
      if (const auto it = m_attempts.find(item.installation); it != m_attempts.end()) {
        item.resolution.status = it->second.status;
        item.messages = it->second.messages;
      } else if (apply && m_started && m_loader && item.installed && !requestedExplicitly(item)) {
        run(item);
      }
    }

    if (isFailure(item.resolution.status)) {
      failed.insert(item.info.identifier);
    }
  }

  if (!apply) {
    return;
  }

  for (const auto& path : std::views::reverse(m_active)) {
    if (!wanted.contains(path) && m_unloader) {
      m_unloader(path / "meta.json");
    }
  }

  std::erase_if(m_active, [&](const Path& path) {
    return !wanted.contains(path);
  });

  std::erase_if(m_attempts, [&](const auto& attempt) {
    return !wanted.contains(attempt.first);
  });
}

void PluginManager::select() {
  m_loading = true;
  const auto* item = selected();
  const bool editable = item && !item->builtin && item->error.empty();
  m_form->setValue("directory", item ? item->directory.generic_string() : glacier::tr("No plugins found"));
  m_form->setValue("identifier", item ? item->info.identifier : "");
  m_enabled->setEnabled(editable);
  m_enabled->setChecked(item && item->enabled);
  for (auto* key : KEYS) {
    auto* input = static_cast<glacier::LineEdit*>(m_form->widget(key));
    input->setEnabled(editable);
    input->setText(item ? field(item->draft, key) : "");
  }

  m_description->setEnabled(editable);
  m_description->setText(item ? field(item->draft, "description") : "");
  m_form->widget("open")->setEnabled(editable);
  message(item ? item->resolution.detail : "");
  m_loading = false;
  updateRow();
  details();
}

void PluginManager::updateRow() {
  auto* item = selected();
  m_buttons[2]->setEnabled(modified());
  m_form->widget("load")->setEnabled(item && m_loader && !modified() && !item->builtin && item->info.type == PluginInfo::Type::Plugin &&
                                     (!isFailure(item->resolution.status) || item->resolution.status == PluginStatus::LoadError) && item->enabled);
  if (!item) {
    return;
  }

  const int row = m_list->selectedRow();
  m_list->setCellText(row, 0, item->info.name + (item->modified() ? " *" : ""));
  m_list->setCellText(row, 2, item->enabled != item->initialEnabled ? glacier::tr("Pending") : glacier::tr(toString(item->resolution.status)));
}

void PluginManager::change(const char* key, std::string_view text) {
  auto* item = selected();
  if (m_loading || !item || item->builtin || !item->error.empty()) {
    return;
  }

  if (text.empty() && !item->original.contains(key)) {
    item->draft.erase(key);
  } else {
    item->draft[key] = std::string(text);
  }

  updateRow();
}

void PluginManager::details() {
  m_details->clearRows();
  auto* item = selected();
  if (!item) {
    return;
  }

  const auto& info = item->info;
  m_details->setFirstColumnWidth(150);
  const auto add = [this](std::string key, std::string text) {
    m_details->addRow({std::move(key), std::move(text)});
  };

  switch (m_tabs->currentIndex()) {
  case 0:
    m_details->setHeaders({glacier::tr("Property"), glacier::tr("Value")});
    add(glacier::tr("Status"), glacier::tr(toString(item->resolution.status)));
    if (!item->resolution.detail.empty()) {
      add(glacier::tr("Reason"), item->resolution.detail);
    }

    for (const auto& note : item->resolution.notes) {
      add(glacier::tr("Note"), note);
    }

    add(glacier::tr("Type"), info.type == PluginInfo::Type::Library ? glacier::tr("Library") : glacier::tr("Plugin"));
    add(glacier::tr("Folder"), item->directory.generic_string());
    add(glacier::tr("Created"), info.dateCreated);
    add(glacier::tr("Modified"), info.lastModified);
    add(glacier::tr("Main script"), info.mainScript + ".as");
    break;
  case 1: {
    m_details->setHeaders({glacier::tr("Dependency"), glacier::tr("Wants"), glacier::tr("Installed"), glacier::tr("Linked")});
    auto dependencies = info.dependencies;
    if (info.type == PluginInfo::Type::Plugin && std::ranges::none_of(dependencies, [](const auto& d) {
          return d.identifier == CORE_LIBRARY_IDENTIFIER;
        })) {
      dependencies.insert(dependencies.begin(), PluginDependency{CORE_LIBRARY_IDENTIFIER, {}, false});
    }

    for (const auto& dependency : dependencies) {
      const auto installed = std::ranges::find_if(m_entries, [&](const auto& other) {
        return other.info.identifier == dependency.identifier && other.error.empty();
      });

      const bool linked = std::ranges::any_of(item->resolution.links, [&](const auto& link) {
        return link.identifier == dependency.identifier;
      });

      m_details->addRow({dependency.identifier + (dependency.optional ? glacier::tr(" (optional)") : ""), dependency.range.text(),
                         installed == m_entries.end() ? glacier::tr("No")
                         : installed->enabled         ? installed->info.version.toString()
                                                      : glacier::tr("Disabled"),
                         linked ? glacier::tr("Yes") : glacier::tr("No")});
    }

    for (const auto& other : m_entries) {
      if (std::ranges::any_of(other.resolution.links, [&](const auto& link) {
            return link.identifier == info.identifier;
          })) {
        m_details->addRow({glacier::tr("Used by"), other.info.identifier, "", ""});
      }
    }

    break;
  }
  case 2: {
    m_details->setHeaders({glacier::tr("Files")});
    m_details->setFirstColumnWidth(m_details->geometry().width);
    if (item->builtin) {
      m_details->addRow({"meta.json"});
      break;
    }

    std::set<std::string> names;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(item->directory, fs::directory_options::skip_permission_denied, ec); !ec && it != fs::recursive_directory_iterator{}; it.increment(ec)) {
      std::error_code error;
      if (!it->is_symlink(error) && it->is_regular_file(error)) {
        names.emplace(it->path().lexically_relative(item->directory).generic_string());
      }
    }

    for (const auto& name : names) {
      m_details->addRow({name});
    }

    break;
  }
  case 3:
    m_details->setHeaders({glacier::tr("Log")});
    m_details->setFirstColumnWidth(m_details->geometry().width);
    if (!item->resolution.detail.empty()) {
      m_details->addRow({item->resolution.detail});
    }

    for (const auto& note : item->resolution.notes) {
      m_details->addRow({note});
    }

    for (const auto& text : item->messages) {
      m_details->addRow({text});
    }

    break;
  }
}

void PluginManager::run(Entry& item) {
  glacier::DiagnosticBag diagnostics;
  const bool ok = m_loader(item.installation / "meta.json", diagnostics);
  item.resolution.status = ok ? PluginStatus::Loaded : PluginStatus::LoadError;
  item.messages.clear();
  for (const auto& entry : diagnostics.entries()) {
    item.messages.push_back(entry.message);
  }

  item.messages.push_back(ok ? glacier::tr("Plugin loaded.") : glacier::tr("Could not load the plugin."));
  m_attempts[item.installation] = {item.resolution.status, item.messages};
  if (ok && std::ranges::find(m_active, item.installation) == m_active.end()) {
    m_active.push_back(item.installation);
  }
}

void PluginManager::load() {
  auto* item = selected();
  if (!item || !m_loader || !m_form->widget("load")->isEnabled()) {
    return;
  }

  run(*item);
  for (size_t i = 0; i < m_entries.size(); ++i) {
    m_list->setCellText(int(i), 2, glacier::tr(toString(m_entries[i].resolution.status)));
  }

  m_tabs->setCurrentIndex(3);
  details();
  message(item->messages.back());
}

bool PluginManager::save() {
  if (!m_ready) {
    return false;
  }

  std::string failure;
  bool settingsChanged = false;
  for (auto& item : m_entries) {
    if (!item.modified()) {
      continue;
    }

    if (item.draft != item.original) {
      std::string error;
      auto parsed = PluginInfo::parse(item.draft, error);
      if (!parsed) {
        failure = error;
      }

      if (!parsed) {
        continue;
      }

      auto updated = item.draft;
      updated["version"] = parsed->version.toString();
      updated["last-modified"] = std::format("{:%FT%TZ}", std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()));
      if (!writeManifest(item.directory, item.original, updated)) {
        failure = glacier::tr("The manifest changed outside the editor or could not be saved.");
        continue;
      }

      item.info = *parsed;
      item.original = item.draft = std::move(updated);
    }

    if (item.enabled != item.initialEnabled) {
      m_settings.settings().setValue(enabledKey(item.info.identifier), item.enabled ? "true" : "false");
      settingsChanged = true;
    }
  }

  if (settingsChanged && !m_settings.save()) {
    failure = glacier::tr("Could not save plugin preferences.");
  }

  if (!failure.empty()) {
    message(failure);
    return false;
  }

  reload(true);
  return true;
}

void PluginManager::cancel() {
  reload();
  closeRequested.emit();
}

void PluginManager::setGeometry(const glacier::Rect& area) {
  glacier::Widget::setGeometry(area);
  if (!m_ready) {
    return;
  }

  const float height = glacier::util::max(m_footer.metrics().height, 32.f);
  m_form->setGeometry({area.x, area.y, area.width, glacier::util::max(1.f, area.height - height - 6)});
  m_footer.layout({area.x, area.bottom() - height, area.width, height}, m_buttons);
  m_list->setFirstColumnWidth(m_list->geometry().width * .4f);
  if (m_details->columnCount() == 1) {
    m_details->setFirstColumnWidth(m_details->geometry().width);
  }
}

bool PluginManager::handleEvent(const glacier::render::InputEvent& event) {
  using enum glacier::render::InputEventType;
  if (!m_ready) {
    return false;
  }

  if (event.type == KeyEscape) {
    cancel();
    return true;
  }

  glacier::FocusChain focus(*this);
  if (event.type == KeyTab) {
    return focus.handleEvent(event);
  }

  if (handleViewScrollBars(event, {m_list, m_details})) {
    return true;
  }

  const glacier::Vec2 point{event.x, event.y};
  if (event.type == MouseDown && event.button == 1) {
    focus.handleEvent(event);
    for (auto* button : m_buttons) {
      if (button->isEnabled() && button->geometry().contains(point)) {
        button->click();
        return true;
      }
    }

    for (auto* table : {m_list, m_details}) {
      if (table->handleClick(point)) {
        return true;
      }
    }
  }

  if (event.type == MouseMove) {
    m_pointer = point;
    for (auto* table : {m_list, m_details}) {
      table->handleMouseMove(point);
    }

    for (auto* button : m_buttons) {
      button->setHovered(button->geometry().contains(point));
    }
  }

  if (event.type == MouseWheel) {
    for (auto* table : {m_list, m_details}) {
      if (table->handleWheel(event.y, m_pointer)) {
        return true;
      }
    }
  }

  if (m_tabs->handleEvent(event)) {
    return true;
  }

  if (m_description->isEnabled() && m_description->isFocused() && m_description->handleEvent(event)) {
    return true;
  }

  if (event.type == KeySpace || event.type == KeyEnter) {
    for (auto* button : m_buttons) {
      if (button->isFocused()) {
        return focus.handleEvent(event);
      }
    }
  }

  return m_form->handleEvent(event);
}
} // namespace editor
