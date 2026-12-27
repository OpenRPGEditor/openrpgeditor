#include "Editor/Scripting/Plugins/PluginManager.hpp"
#include "Editor/App/FormBindings.hpp"
#include "Editor/App/ViewInput.hpp"
#include "Editor/Map/DungeonGenerator.hpp"
#include "Editor/Scripting/Plugins/PluginManager.ui.hpp"
#include "Editor/Scripting/Plugins/PluginPaths.hpp"
#include "Editor/Scripting/Plugins/PluginResolver.hpp"
#include "glacier/core/Resource.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "Utils/AtomicFile.hpp"
#include <format>

#include "glacier/core/Types.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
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

// Permissions stay local to the installation, including the target of a
// linked development checkout. An identifier alone never grants access.
std::string shaderKey(std::string_view identifier, const fs::path& directory) {
  std::string key = "shaders/id-";
  for (const unsigned char value : identifier) {
    key += std::format("{:02x}", value);
  }

  key += "/path-";
  for (const auto value : directory.generic_u8string()) {
    key += std::format("{:02x}", static_cast<unsigned char>(value));
  }

  return key;
}

} // namespace

PluginManager::PluginManager(const Path& settingsDirectory) {
  if (!settingsDirectory.empty()) {
    m_settings.setConfigDirectory(settingsDirectory);
  }

  m_form = emplaceChild<glacier::JsonLayout>();
  FormBindings form(*m_form, "PluginManager");
  if (!form.load<glacier::generated::PLUGIN_MANAGER>()) {
    return;
  }

  form.bind(m_list, "plugins");
  form.bind(m_details, "details");
  form.bind(m_tabs, "sections");
  form.bind(m_enabled, "enabled");
  form.bind(m_shaders, "shaders");
  form.bind(m_description, "description");
  form.bind(m_open, "open");
  form.bind(m_load, "load");
  form.bind(m_buttonRow, "footer");
  form.bind(m_buttons.at(0), "ok");
  form.bind(m_buttons.at(1), "cancel");
  form.bind(m_buttons.at(2), "apply");
  std::array<glacier::LineEdit*, KEYS.size()> fields{};
  for (std::size_t index = 0; index < KEYS.size(); ++index) {
    form.bind(fields.at(index), KEYS.at(index));
  }

  if (!form.valid()) {
    return;
  }

  if (const float height = m_footer.metrics().height; height > m_buttonRow->minimumSize().height) {
    m_buttonRow->setFixedHeight(height);
  }

  for (std::size_t index = 0; index < KEYS.size(); ++index) {
    fields.at(index)->textChanged.connect([this, key = KEYS.at(index)](std::string_view text) {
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

  m_shaders->toggled.connect([this](bool allowed) {
    if (auto* item = selected(); item != nullptr && !m_loading && m_shaders->isEnabled()) {
      item->shaders = allowed;
      message(glacier::tr("Allow image shaders only for plugins you trust. Apply reloads this plugin."));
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

  m_buttons.at(0)->clicked.connect([this] {
    if (save()) {
      closeRequested.emit();
    }
  });

  m_buttons.at(1)->clicked.connect([this] {
    cancel();
  });
  m_buttons.at(2)->clicked.connect([this] {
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
  m_shaders->setToolTip(glacier::tr("Allow this installed plugin to run GLSL effects on its own images. Enable only for plugins you trust."));
  m_list->setHeaders({glacier::tr("Name"), glacier::tr("Version"), glacier::tr("Status")});
  m_tabs->setTabText(0, glacier::tr("Status"));
  m_tabs->setTabText(1, glacier::tr("Dependencies"));
  m_tabs->setTabText(2, glacier::tr("Files"));
  m_tabs->setTabText(3, glacier::tr("Log"));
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

  constexpr std::array builtins{CORE_LIBRARY_IDENTIFIER, "ore.effects", DungeonGenerator::IDENTIFIER};
  for (const auto* id : builtins) {
    const auto directory = std::format(":/assets/plugins/{}", id);
    if (const auto bytes = glacier::Resource::read(directory + "/meta.json")) {
      add(directory, Json::parse(bytes->begin(), bytes->end(), nullptr, false), true);
    }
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
      if (trusted && item.error.empty() && item.info.type == PluginInfo::Type::Plugin) {
        item.shaders = item.initialShaders = m_settings.settings().value(shaderKey(item.info.identifier, item.directory)) == "true";
      }

      if (item.installed && item.error.empty()) {
        ++installedCounts[item.info.identifier];
      }
    }
  }

  std::vector<PluginCandidate> candidates;
  std::vector<PluginCandidate> installed;
  for (auto& item : m_entries) {
    const auto duplicates = item.installed ? installedCounts[item.info.identifier] : counts[item.info.identifier];
    if (item.error.empty() && !item.builtin && (duplicates > 1 || std::ranges::any_of(builtins, [&](const char* id) {
                                                  return item.info.identifier == id;
                                                }))) {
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
      const auto found = resolved.plugins.find(id);
      if (found == resolved.plugins.end()) {
        resolved.loadOrder.push_back(id);
      } else if (found->second.status == PluginStatus::NotNeeded && std::ranges::any_of(builtins, [&](const char* builtin) {
                   return id == builtin;
                 })) {
        // A project preview can depend on a bundled library even when no
        // installed plugin needs it. Keep installed plugin decisions intact.
        found->second = all.plugins.at(id);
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

bool PluginManager::shadersAllowed(const Path& manifest) const {
  for (const auto& item : m_entries) {
    if (item.initialShaders && item.installed && item.error.empty() && item.info.type == PluginInfo::Type::Plugin && manifest == item.installation / "meta.json") {
      std::error_code error;
      const auto directory = fs::canonical(item.installation, error);
      return !error && directory == item.directory;
    }
  }

  return false;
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
      auto attempt = m_attempts.find(item.installation);
      const bool restart = apply && attempt != m_attempts.end() && attempt->second.shaders != item.initialShaders;
      if (restart) {
        // Revoke old handles even when the replacement plugin fails to load.
        if (std::erase(m_active, item.installation) != 0 && m_unloader) {
          m_unloader(item.installation / "meta.json");
        }

        m_attempts.erase(attempt);
        attempt = m_attempts.end();
      }

      if (attempt != m_attempts.end()) {
        item.resolution.status = attempt->second.status;
        item.messages = attempt->second.messages;
      } else if (apply && m_loader && item.installed && (restart || (m_started && !requestedExplicitly(item)))) {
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
  m_shaders->setEnabled(editable && item->installed && item->info.type == PluginInfo::Type::Plugin);
  m_shaders->setChecked(item != nullptr && item->shaders);
  for (auto* key : KEYS) {
    auto* input = static_cast<glacier::LineEdit*>(m_form->widget(key));
    input->setEnabled(editable);
    input->setText(item ? field(item->draft, key) : "");
  }

  m_description->setEnabled(editable);
  m_description->setText(item ? field(item->draft, "description") : "");
  m_open->setEnabled(editable);
  message(item ? item->resolution.detail : "");
  m_loading = false;
  updateRow();
  details();
}

void PluginManager::updateRow() {
  auto* item = selected();
  m_buttons.at(2)->setEnabled(modified());
  m_load->setEnabled(item != nullptr && m_loader && !modified() && !item->builtin && item->info.type == PluginInfo::Type::Plugin &&
                     (!isFailure(item->resolution.status) || item->resolution.status == PluginStatus::LoadError) && item->enabled);
  if (!item) {
    return;
  }

  const int row = m_list->selectedRow();
  m_list->setCellText(row, 0, item->info.name + (item->modified() ? " *" : ""));
  m_list->setCellText(row, 2, item->enabled != item->initialEnabled || item->shaders != item->initialShaders ? glacier::tr("Pending") : glacier::tr(toString(item->resolution.status)));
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
      const auto script = std::format("src/{}.as", info.mainScript);
      if (glacier::Resource::exists(item->directory.generic_string() + "/" + script)) {
        m_details->addRow({script});
      }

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
  m_attempts.insert_or_assign(item.installation, Attempt{.status = item.resolution.status, .messages = item.messages, .shaders = item.initialShaders});
  if (ok && std::ranges::find(m_active, item.installation) == m_active.end()) {
    m_active.push_back(item.installation);
  }
}

void PluginManager::load() {
  auto* item = selected();
  if (item == nullptr || !m_loader || !m_load->isEnabled()) {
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

    if (item.shaders != item.initialShaders && item.installed) {
      m_settings.settings().setValue(shaderKey(item.info.identifier, item.directory), item.shaders ? "true" : "false");
      settingsChanged = true;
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

  m_form->setGeometry(area);
  m_footer.layout(m_buttonRow->geometry(), m_buttons);
  m_list->setFirstColumnWidth(m_list->geometry().width * .4F);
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
    m_form->handleEvent({.type = FocusLost});
    cancel();
    return true;
  }

  if (handleViewScrollBars(event, {m_list, m_details})) {
    return true;
  }

  const glacier::Vec2 point{.x = event.x, .y = event.y};
  if (event.type == MouseDown && event.button == 1) {
    for (auto* table : {m_list, m_details}) {
      if (table->geometry().contains(point)) {
        glacier::FocusChain(*m_form).handleEvent(event);
        return table->handleClick(point, event.clicks);
      }
    }

    if (m_tabs->tabAt(point) >= 0) {
      glacier::FocusChain(*m_form).handleEvent(event);
    }
  }

  if (event.type == MouseMove) {
    m_pointer = point;
    for (auto* table : {m_list, m_details}) {
      table->handleMouseMove(point);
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

  return m_form->handleEvent(event);
}
} // namespace editor
