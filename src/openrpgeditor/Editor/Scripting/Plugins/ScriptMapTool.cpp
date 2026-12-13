#include "Editor/Scripting/Plugins/ScriptMapTool.hpp"

#include "Database/Map.hpp"

#include <angelscript.h>
#include <scriptarray/scriptarray.h>

#include <new>

using Cell = TilePainter::Cell;

MapToolStroke* ScriptMapStroke::stroke() const {
  if (!m_stroke) {
    if (asIScriptContext* context = asGetActiveContext()) {
      context->SetException("The stroke is over: a MapStroke only works while the editor calls the tool with it");
    }
  }
  return m_stroke;
}

ScriptMapTool::ScriptMapTool(PluginHost& host, ScriptObject object, std::string identifier)
: m_host(host)
, m_object(std::move(object))
, m_stroke(new ScriptMapStroke)
, m_identifier(std::move(identifier))
, m_name(m_host.callString(m_object, "string name() const"))
, m_description(m_host.callString(m_object, "string description() const"))
, m_icon(m_host.callString(m_object, "string icon() const"))
, m_undoText(m_host.callString(m_object, "string undoText() const"))
, m_needsSelection(m_host.callBool(m_object, "bool needsSelection() const", true))
, m_usesQuarters(m_host.callBool(m_object, "bool usesQuarters() const", false)) {
  if (m_name.empty()) {
    m_name = m_object.get()->GetObjectType()->GetName();
  }
}

ScriptMapTool::~ScriptMapTool() { m_stroke->release(); }

std::string ScriptMapTool::undoText(const bool regionMode) const { return m_undoText.empty() ? IMapTool::undoText(regionMode) : m_undoText; }

void ScriptMapTool::call(const char* declaration, MapToolStroke& stroke) {
  if (!m_object.get()) {
    return;
  }
  m_stroke->setStroke(&stroke);
  m_host.call(m_object, declaration, m_stroke);
  m_stroke->setStroke(nullptr);
}

namespace {
// MapCell, a tile, or a quarter of one, on the map
void constructCell(const int x, const int y, Cell* self) { new (self) Cell{x, y}; }

std::vector<Cell> cellsOf(const CScriptArray* array) {
  std::vector<Cell> cells;
  if (!array) {
    return cells;
  }
  cells.reserve(array->GetSize());
  for (asUINT i = 0; i < array->GetSize(); ++i) {
    cells.push_back(*static_cast<const Cell*>(array->At(i)));
  }
  return cells;
}

CScriptArray* arrayOf(const std::vector<Cell>& cells) {
  asIScriptContext* context = asGetActiveContext();
  asITypeInfo* type = context->GetEngine()->GetTypeInfoByDecl("array<MapCell>");
  CScriptArray* array = CScriptArray::Create(type, static_cast<asUINT>(cells.size()));
  for (asUINT i = 0; i < cells.size(); ++i) {
    *static_cast<Cell*>(array->At(i)) = cells[i];
  }
  return array;
}

// Each method checks the stroke is still going on; if it isn't, the script gets an exception and the value is unused
template <typename Value, typename Read>
Value read(const ScriptMapStroke* self, Read&& read, Value fallback = {}) {
  if (MapToolStroke* stroke = self->stroke()) {
    return read(*stroke);
  }
  return fallback;
}

int strokeX(const ScriptMapStroke* self) {
  return read<int>(self, [](const MapToolStroke& s) { return s.point().x; });
}
int strokeY(const ScriptMapStroke* self) {
  return read<int>(self, [](const MapToolStroke& s) { return s.point().y; });
}
int strokeQuarterX(const ScriptMapStroke* self) {
  return read<int>(self, [](const MapToolStroke& s) { return s.point().quarterX; });
}
int strokeQuarterY(const ScriptMapStroke* self) {
  return read<int>(self, [](const MapToolStroke& s) { return s.point().quarterY; });
}
int startX(const ScriptMapStroke* self) {
  return read<int>(self, [](const MapToolStroke& s) { return s.start().x; });
}
int startY(const ScriptMapStroke* self) {
  return read<int>(self, [](const MapToolStroke& s) { return s.start().y; });
}
int startQuarterX(const ScriptMapStroke* self) {
  return read<int>(self, [](const MapToolStroke& s) { return s.start().quarterX; });
}
int startQuarterY(const ScriptMapStroke* self) {
  return read<int>(self, [](const MapToolStroke& s) { return s.start().quarterY; });
}
int previousX(const ScriptMapStroke* self) {
  return read<int>(self, [](const MapToolStroke& s) { return s.previous().x; });
}
int previousY(const ScriptMapStroke* self) {
  return read<int>(self, [](const MapToolStroke& s) { return s.previous().y; });
}
int previousQuarterX(const ScriptMapStroke* self) {
  return read<int>(self, [](const MapToolStroke& s) { return s.previous().quarterX; });
}
int previousQuarterY(const ScriptMapStroke* self) {
  return read<int>(self, [](const MapToolStroke& s) { return s.previous().quarterY; });
}

int mapWidth(const ScriptMapStroke* self) {
  return read<int>(self, [](const MapToolStroke& s) { return s.map().width(); });
}
int mapHeight(const ScriptMapStroke* self) {
  return read<int>(self, [](const MapToolStroke& s) { return s.map().height(); });
}
int tileAt(const int x, const int y, const int layer, const ScriptMapStroke* self) {
  return read<int>(self, [&](const MapToolStroke& s) { return layer >= 0 ? s.map().tileAt(x, y, layer) : 0; });
}

bool hasSelection(const ScriptMapStroke* self) {
  return read<bool>(self, [](const MapToolStroke& s) { return s.hasSelection(); });
}
int selectionWidth(const ScriptMapStroke* self) {
  return read<int>(self, [](const MapToolStroke& s) { return s.selection().width; });
}
int selectionHeight(const ScriptMapStroke* self) {
  return read<int>(self, [](const MapToolStroke& s) { return s.selection().height; });
}
bool regionMode(const ScriptMapStroke* self) {
  return read<bool>(self, [](const MapToolStroke& s) { return s.isRegionMode(); });
}
int region(const ScriptMapStroke* self) {
  return read<int>(self, [](const MapToolStroke& s) { return s.region(); });
}

void paint(const CScriptArray* cells, const int originX, const int originY, const ScriptMapStroke* self) {
  if (MapToolStroke* stroke = self->stroke()) {
    stroke->paint(cellsOf(cells), originX, originY);
  }
}
void erase(const CScriptArray* cells, const ScriptMapStroke* self) {
  if (MapToolStroke* stroke = self->stroke()) {
    stroke->erase(cellsOf(cells));
  }
}
void drawTile(const int x, const int y, const int layer, const int tileId, const ScriptMapStroke* self) {
  MapToolStroke* stroke = self->stroke();
  if (!stroke) {
    return;
  }
  if (layer < 0 || layer > 3) {
    asGetActiveContext()->SetException("drawTile() draws on layers 0 to 3, see setShadow() and setRegion()");
    return;
  }
  // A one cell selection with just that layer, so autotiles join up as the Pencil's do
  TilePainter::Stamp stamp{.width = 1, .height = 1, .cells = {{-1, -1, -1, -1}}};
  stamp.cells[0][layer] = tileId;
  stroke->painter().fill({{x, y}}, stamp, x, y);
}
bool hasShadow(const int quarterX, const int quarterY, const ScriptMapStroke* self) {
  return read<bool>(self, [&](MapToolStroke& s) { return s.painter().hasShadow(quarterX, quarterY); });
}
void setShadow(const int quarterX, const int quarterY, const bool shadow, const ScriptMapStroke* self) {
  if (MapToolStroke* stroke = self->stroke()) {
    stroke->painter().setShadow(quarterX, quarterY, shadow);
  }
}
void setRegion(const int x, const int y, const int region, const ScriptMapStroke* self) {
  if (MapToolStroke* stroke = self->stroke()) {
    stroke->painter().drawRegion(x, y, region);
  }
}

CScriptArray* rectangleCells(const int x0, const int y0, const int x1, const int y1, const ScriptMapStroke*) { return arrayOf(TilePainter::rectangleCells(x0, y0, x1, y1)); }
CScriptArray* ellipseCells(const int x0, const int y0, const int x1, const int y1, const ScriptMapStroke*) { return arrayOf(TilePainter::ellipseCells(x0, y0, x1, y1)); }
CScriptArray* lineCells(const int x0, const int y0, const int x1, const int y1, const ScriptMapStroke*) { return arrayOf(TilePainter::lineCells(x0, y0, x1, y1)); }
CScriptArray* floodCells(const int x, const int y, const ScriptMapStroke* self) {
  return arrayOf(read<std::vector<Cell>>(self, [&](const MapToolStroke& s) { return TilePainter::floodCells(s.map(), x, y, s.isRegionMode()); }));
}
CScriptArray* selectionCells(const int x, const int y, const ScriptMapStroke* self) {
  return arrayOf(read<std::vector<Cell>>(self, [&](const MapToolStroke& s) { return s.selectionCells(x, y); }));
}

void setPreview(const CScriptArray* cells, const ScriptMapStroke* self) {
  if (MapToolStroke* stroke = self->stroke()) {
    stroke->setPreview(cellsOf(cells));
  }
}
void setPaintPreview(const CScriptArray* cells, const int originX, const int originY, const ScriptMapStroke* self) {
  if (MapToolStroke* stroke = self->stroke()) {
    stroke->setPaintPreview(cellsOf(cells), originX, originY);
  }
}
void setPreviewQuarters(const CScriptArray* quarters, const ScriptMapStroke* self) {
  if (MapToolStroke* stroke = self->stroke()) {
    stroke->setPreviewQuarters(cellsOf(quarters));
  }
}
void clearPreview(const ScriptMapStroke* self) {
  if (MapToolStroke* stroke = self->stroke()) {
    stroke->clearPreview();
  }
}
} // namespace

bool ScriptMapTool::registerBindings(asIScriptEngine* engine) {
  int r = engine->RegisterObjectType("MapCell", sizeof(Cell), asOBJ_VALUE | asOBJ_POD | asOBJ_APP_CLASS_ALLINTS | asGetTypeTraits<Cell>());
  if (r >= 0) {
    r = engine->RegisterObjectProperty("MapCell", "int x", asOFFSET(Cell, x));
  }
  if (r >= 0) {
    r = engine->RegisterObjectProperty("MapCell", "int y", asOFFSET(Cell, y));
  }
  if (r >= 0) {
    r = engine->RegisterObjectBehaviour("MapCell", asBEHAVE_CONSTRUCT, "void f(int x, int y)", asFUNCTION(constructCell), asCALL_CDECL_OBJLAST);
  }

  if (r >= 0) {
    r = engine->RegisterObjectType("MapStroke", 0, asOBJ_REF);
  }
  if (r >= 0) {
    r = engine->RegisterObjectBehaviour("MapStroke", asBEHAVE_ADDREF, "void f()", asMETHOD(ScriptMapStroke, addRef), asCALL_THISCALL);
  }
  if (r >= 0) {
    r = engine->RegisterObjectBehaviour("MapStroke", asBEHAVE_RELEASE, "void f()", asMETHOD(ScriptMapStroke, release), asCALL_THISCALL);
  }
  const std::pair<const char*, asSFuncPtr> methods[] = {
      {"int get_x() const property", asFUNCTION(strokeX)},
      {"int get_y() const property", asFUNCTION(strokeY)},
      {"int get_quarterX() const property", asFUNCTION(strokeQuarterX)},
      {"int get_quarterY() const property", asFUNCTION(strokeQuarterY)},
      {"int get_startX() const property", asFUNCTION(startX)},
      {"int get_startY() const property", asFUNCTION(startY)},
      {"int get_startQuarterX() const property", asFUNCTION(startQuarterX)},
      {"int get_startQuarterY() const property", asFUNCTION(startQuarterY)},
      {"int get_previousX() const property", asFUNCTION(previousX)},
      {"int get_previousY() const property", asFUNCTION(previousY)},
      {"int get_previousQuarterX() const property", asFUNCTION(previousQuarterX)},
      {"int get_previousQuarterY() const property", asFUNCTION(previousQuarterY)},
      {"int get_mapWidth() const property", asFUNCTION(mapWidth)},
      {"int get_mapHeight() const property", asFUNCTION(mapHeight)},
      {"int tileAt(int x, int y, int layer) const", asFUNCTION(tileAt)},
      {"bool get_hasSelection() const property", asFUNCTION(hasSelection)},
      {"int get_selectionWidth() const property", asFUNCTION(selectionWidth)},
      {"int get_selectionHeight() const property", asFUNCTION(selectionHeight)},
      {"bool get_regionMode() const property", asFUNCTION(regionMode)},
      {"int get_region() const property", asFUNCTION(region)},
      {"void paint(const array<MapCell>@+ cells, int originX, int originY)", asFUNCTION(paint)},
      {"void erase(const array<MapCell>@+ cells)", asFUNCTION(erase)},
      {"void drawTile(int x, int y, int layer, int tileId)", asFUNCTION(drawTile)},
      {"bool hasShadow(int quarterX, int quarterY) const", asFUNCTION(hasShadow)},
      {"void setShadow(int quarterX, int quarterY, bool shadow)", asFUNCTION(setShadow)},
      {"void setRegion(int x, int y, int region)", asFUNCTION(setRegion)},
      {"array<MapCell>@ rectangleCells(int x0, int y0, int x1, int y1) const", asFUNCTION(rectangleCells)},
      {"array<MapCell>@ ellipseCells(int x0, int y0, int x1, int y1) const", asFUNCTION(ellipseCells)},
      {"array<MapCell>@ lineCells(int x0, int y0, int x1, int y1) const", asFUNCTION(lineCells)},
      {"array<MapCell>@ floodCells(int x, int y) const", asFUNCTION(floodCells)},
      {"array<MapCell>@ selectionCells(int x, int y) const", asFUNCTION(selectionCells)},
      {"void setPreview(const array<MapCell>@+ cells)", asFUNCTION(setPreview)},
      {"void setPaintPreview(const array<MapCell>@+ cells, int originX, int originY)", asFUNCTION(setPaintPreview)},
      {"void setPreviewQuarters(const array<MapCell>@+ quarters)", asFUNCTION(setPreviewQuarters)},
      {"void clearPreview()", asFUNCTION(clearPreview)},
  };
  for (const auto& [declaration, function] : methods) {
    if (r >= 0) {
      r = engine->RegisterObjectMethod("MapStroke", declaration, function, asCALL_CDECL_OBJLAST);
    }
  }

  // The interface a drawing tool implements; ore.core's MapTool implements it with what most tools want
  if (r >= 0) {
    r = engine->RegisterInterface("IScriptableMapTool");
  }
  for (const char* method : {"string name() const", "string description() const", "string icon() const", "string undoText() const", "bool needsSelection() const", "bool usesQuarters() const",
                             "void begin(MapStroke@ stroke)", "void move(MapStroke@ stroke)", "void end(MapStroke@ stroke)", "void cancel(MapStroke@ stroke)", "void hover(MapStroke@ stroke)"}) {
    if (r >= 0) {
      r = engine->RegisterInterfaceMethod("IScriptableMapTool", method);
    }
  }
  return r >= 0;
}
