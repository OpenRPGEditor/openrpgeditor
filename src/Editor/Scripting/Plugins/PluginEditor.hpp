#pragma once
#include "Editor/App/ViewInput.hpp"
#include "Editor/Scripting/Plugins/PluginUi.hpp"
#include "Editor/Scripting/Plugins/ShaderPreview.hpp"
#include "glacier/core/DiagnosticBag.hpp"
#include "glacier/Glacier.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include <filesystem>
#include <vector>

namespace editor {
class PluginEditor final : public glacier::Widget {
public:
  using Path = std::filesystem::path;
  explicit PluginEditor(ore::script::PluginUi::RegisterBindings bindings = {});
  ShaderPreview& showShaderPreview();

  [[nodiscard]] bool showingShaders() const {
    return m_mode == Mode::Shaders;
  }

  void discover(const Path& projectPlugins, const Path& userPlugins);
  bool create(const Path& directory);
  bool open(const Path& file, const Path& layout = {});
  bool save();
  bool run(ore::script::PluginUi::ShaderBackend shaders = {});
  bool loadInto(const Path& manifest, ore::script::PluginUi& runtime, glacier::DiagnosticBag& diagnostics, ore::script::PluginUi::ShaderBackend shaders = {}) const;
  [[nodiscard]] bool modified() const;

  [[nodiscard]] int projectCount() const {
    return int(m_projects.size());
  }

  [[nodiscard]] const glacier::JsonLayout& form() const {
    return m_form;
  }

  [[nodiscard]] glacier::ScriptEditor& script() {
    return *m_script;
  }

  [[nodiscard]] glacier::LayoutEditor& designer() {
    return *m_design;
  }

  [[nodiscard]] ore::script::PluginUi& preview() {
    return *m_runtime;
  }

  [[nodiscard]] std::string_view status() const {
    return m_status->text();
  }

  void setGeometry(const glacier::Rect& area) override;
  bool handleEvent(const glacier::render::InputEvent& event);
  void render(glacier::render::Renderer& renderer, const glacier::Theme& theme) override;

private:
  struct Project {
    Path file;
    Path layout;
    std::string name;
    std::string version;
    std::string identifier;
    std::string author;
  };

  enum class Mode {
    Script,
    Design,
    Preview,
    Shaders,
  };

  static bool describe(const Path& file, Project& result);
  bool read(Project project);
  bool fail(std::string message);
  void action(std::string_view id);
  void select(Mode mode);
  [[nodiscard]] bool pluginModified() const;
  void refresh();
  void showMessages();
  void updateSaveActions();
  bool loadForm();
  ore::script::PluginUi::RegisterBindings m_bindings;
  glacier::JsonLayout m_form{this};
  std::vector<glacier::PushButton*> m_buttons;
  glacier::Widget* m_workspace{};
  glacier::Widget* m_tools{};
  glacier::Widget* m_shaderPanel{};
  ShaderPreview* m_shaders{};
  glacier::ScriptEditor* m_script{};
  glacier::LayoutEditor* m_design{};
  ore::script::PluginUi* m_runtime{};
  glacier::TableView* m_list{};
  glacier::TableView* m_messages{};
  glacier::Label* m_title{};
  glacier::Label* m_status{};
  glacier::FileDialog m_dialog;
  Path m_projectRoot;
  Path m_userRoot;
  std::vector<Project> m_projects;
  Project m_current;
  std::string m_savedScript;
  std::string m_savedLayout;
  Mode m_mode = Mode::Script;
  bool m_creating{};
  bool m_ready{};
  bool m_hasLayout{};
  ViewPointer m_pointer;
};
} // namespace editor
