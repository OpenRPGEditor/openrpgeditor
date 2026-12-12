#include "Editor/Project/Templates/TemplatesCommand.hpp"
#include "Database/Templates.hpp"
#include "Editor/App/Application.hpp"
#include "Editor/Database/IDBEditorTab.hpp"

#include "imgui.h"

TemplatesCommand::TemplatesCommand(Template* templ)
: m_currentTemplate(templ) {}

void TemplatesCommand::draw() {};