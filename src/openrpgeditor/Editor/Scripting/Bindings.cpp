#include "Editor/Scripting/Bindings.hpp"

#include "Editor/App/MainWindow.hpp"
#include "Editor/Scripting/ScriptEngine.hpp"

#include "Editor/Scripting/ImGui/ImGuiCoreOperations.hpp"
#include "Editor/Scripting/DatabaseEditorBinding.hpp"
#include "Editor/Scripting/ImGui/ImGuiMath.hpp"
void ImGuiBindings();

void RegisterBindings() {
  const auto engine = ScriptEngine::instance().engine();
  MainWindow::RegisterBindings();
  ImGuiMathBindings(engine);
  ImGuiCoreOperationBindings(engine);
  RegisterDatabaseEditor(engine);
}
