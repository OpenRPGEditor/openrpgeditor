#pragma once

#include "Editor/Scripting/Plugins/PluginResolver.hpp"
#include "glacier/core/SettingsManager.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/input/TextEdit.hpp"
#include <filesystem>
#include <functional>
#include <map>
#include <nlohmann/json.hpp>

namespace editor {
class PluginManager final : public glacier::Widget {
public:
  using Path = std::filesystem::path;
  using Loader = std::function<bool(const Path&, glacier::DiagnosticBag&)>;
  using Unloader = std::function<void(const Path&)>;
  explicit PluginManager(const Path& settingsDirectory = {});
  void setLoader(Loader loader, Unloader unloader = {});
  void startInstalled(const Path& explicitPlugin = {});
  void discover(const Path& projectPlugins, const Path& userPlugins);
  [[nodiscard]] bool shadersAllowed(const Path& manifest) const;
  bool save();
  [[nodiscard]] bool modified() const;
  bool handleEvent(const glacier::render::InputEvent& event);
  void setGeometry(const glacier::Rect& area) override;
  glacier::Signal<const Path&> openRequested;
  glacier::Signal<> closeRequested;

private:
  struct Entry {
    // Keep the user-selected installation path for the sandbox and the canonical target for saving.
    Path directory;
    Path installation;
    PluginInfo info;
    PluginResolution resolution;
    std::string error;
    nlohmann::ordered_json original;
    nlohmann::ordered_json draft;
    std::vector<std::string> messages;
    bool builtin{};
    bool installed{};
    bool enabled{true};
    bool initialEnabled{true};
    bool shaders{};
    bool initialShaders{};

    [[nodiscard]] bool modified() const {
      return draft != original || enabled != initialEnabled || shaders != initialShaders;
    }
  };

  Entry* selected();

  struct Attempt {
    PluginStatus status;
    std::vector<std::string> messages;
    bool shaders{};
  };

  void reload(bool apply = false);
  void synchronize(bool apply);
  void run(Entry& item);
  bool requestedExplicitly(const Entry& item) const;
  void select();
  void details();
  void updateRow();
  void change(const char* key, std::string_view text);
  void load();
  void cancel();
  void translate();
  void message(std::string text);
  Path m_project;
  Path m_user;
  std::vector<Entry> m_entries;
  glacier::SettingsManager m_settings{"OpenRPGEditor", "OpenRPGEditor", "plugins.json"};
  Loader m_loader;
  Unloader m_unloader;
  std::map<Path, Attempt> m_attempts;
  std::vector<Path> m_active;
  Path m_explicitPlugin;
  bool m_started{};
  glacier::JsonLayout* m_form{};
  glacier::TableView* m_list{};
  glacier::TableView* m_details{};
  glacier::TabWidget* m_tabs{};
  glacier::TextEdit* m_description{};
  glacier::CheckBox* m_enabled{};
  glacier::CheckBox* m_shaders{};
  glacier::PushButton* m_open{};
  glacier::PushButton* m_load{};
  glacier::Widget* m_buttonRow{};
  glacier::DialogButtonBox m_footer;
  glacier::DialogButtonBox::Buttons m_buttons{};
  glacier::ScopedConnection m_translation;
  glacier::Vec2 m_pointer{};
  bool m_loading{};
  bool m_ready{};
};
} // namespace editor
