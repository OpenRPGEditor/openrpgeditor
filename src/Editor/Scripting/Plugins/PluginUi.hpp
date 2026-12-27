#pragma once

#include "Editor/Map/DungeonGenerator.hpp"
#include "Editor/Scripting/Plugins/CommandRegistration.hpp"
#include "Editor/Scripting/Plugins/PluginMapTools.hpp"
#include "glacier/core/DiagnosticBag.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/input/ScriptEditor.hpp"

#include "glacier/render/RenderTypes.hpp"
#include <filesystem>
#include <functional>
#include <memory>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace glacier {
class LayoutEditor;
}

namespace ore::script {
class Bindings;

// Each panel owns its script module and layout. Registered host objects must outlive the panel.
class PluginUi final : public glacier::Widget {
public:
  using ShaderBackend = std::optional<glacier::render::BackendType>;
  using RegisterBindings = std::function<void(Bindings&)>;

  struct Action {
    std::string id, icon, label, description;
    bool checked{};
  };

  void setLogger(std::function<void(std::string_view)> log) {
    m_log = std::move(log);
  }

  [[nodiscard]] size_t revision() const {
    return m_revision;
  }

  [[nodiscard]] std::vector<std::string> mapTools() const;
  bool describeTool(std::string_view id, PluginMapTools::Tool& tool);
  bool stroke(std::string_view id, PluginMapTools::Phase phase, PluginMapTools::Stroke& stroke);
  [[nodiscard]] bool generateDungeon(int width, int height, const editor::DungeonGenerator::Options& options, std::vector<int>& tiles);
  [[nodiscard]] glacier::Image actionImage(std::string_view path);
  std::vector<Action> actions();
  bool trigger(std::string_view id);
  void drawPlugin();
  void projectOpened();
  void projectClosed();

  using ProjectRoot = std::function<std::filesystem::path()>;

  // Resolve the project at each read. Child command editors inherit the provider.
  void setProjectRootProvider(ProjectRoot provider) {
    m_projectRoot = std::move(provider);
  }

  static std::filesystem::path directoryForScript(const std::filesystem::path& file);

  explicit PluginUi(glacier::Widget* parent = nullptr);
  ~PluginUi() override;

  // Resolve the current draft against registered host declarations only.
  [[nodiscard]] static glacier::ScriptTypeResolver typeResolver(RegisterBindings registerBindings = {});

  // Compile and reload the resulting bytecode without running initializers or callbacks.
  bool compileScript(std::string_view source, const std::string& section, std::string& bytecode, const RegisterBindings& registerBindings = {});
  // Failed reloads leave the previous panel and its callbacks usable.
  bool loadScript(std::string_view source, const RegisterBindings& registerBindings = {}, const std::filesystem::path& pluginDirectory = {}, const std::filesystem::path& sourceFile = {},
                  std::optional<std::string_view> layout = {}, ShaderBackend shaders = {});

  struct DatabaseTab {
    std::string id;
    std::string title;
  };

  [[nodiscard]] std::vector<std::string> fileExtensions() const;
  [[nodiscard]] std::vector<DatabaseTab> databaseTabs() const;
  bool openDatabaseTab(std::string_view id, PluginUi& target) const;

  // A command form runs in a fresh module. Discard the target to cancel the edit.
  bool openCommandEditor(const nlohmann::ordered_json& command, PluginUi& target) const;
  [[nodiscard]] std::vector<CommandRegistration> commandEditors(CommandEngine engine) const;
  void retireCommandEditors();
  void cancelCommandEditor() noexcept;
  bool applyCommandEditor(nlohmann::ordered_json& draft) const;
  bool loadLayout(std::string_view json);
  bool handleEvent(const glacier::render::InputEvent& event);
  void setGeometry(const glacier::Rect& rect) override;

  // Leaving edit mode applies the design to the running plugin if it validates.
  bool setEditing(bool editing);
  [[nodiscard]] bool isEditing() const;
  [[nodiscard]] glacier::LayoutEditor& editor();

  [[nodiscard]] glacier::JsonLayout& view() const {
    return *m_view;
  }

  [[nodiscard]] std::string_view source() const;

  [[nodiscard]] glacier::DiagnosticBag& diagnostics() {
    return m_diagnostics;
  }

private:
  friend struct CommandEditors;
  class Session;
  ProjectRoot m_projectRoot;
  std::function<void(std::string_view)> m_log;
  size_t m_revision{};
  glacier::DiagnosticBag m_diagnostics;
  glacier::JsonLayout* m_view;
  glacier::LayoutEditor* m_editor{};
  std::string m_source;
  std::unique_ptr<Session> m_session;
  mutable bool m_running{};
  bool install(std::unique_ptr<Session> next);
};
} // namespace ore::script
