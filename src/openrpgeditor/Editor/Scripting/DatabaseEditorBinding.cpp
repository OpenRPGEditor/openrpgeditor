#include "Editor/Scripting/DatabaseEditorBinding.hpp"

#include "angelscript.h"
#include "Editor/Database/DatabaseEditor.hpp"

static bool IsDatabaseEditorReady() { return DatabaseEditor::instance() && DatabaseEditor::instance()->isReady(); }

void RegisterDatabaseEditor(asIScriptEngine* engine) {
  int r = engine->RegisterGlobalFunction("bool IsDatabaseEditorReady()", asFUNCTION(IsDatabaseEditorReady), asCALL_CDECL);
  assert(r >= 0);
  // TODO: IEditorTab related API
}
