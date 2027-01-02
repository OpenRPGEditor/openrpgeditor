#include "Editor/Scripting/Plugins/PluginMapTools.hpp"

#include "Database/TileHelper.hpp"
#include "Database/TilePainter.hpp"
#include <angelscript.h>
#include <magic_enum/magic_enum.hpp>
#include <optional>
#include <scriptarray/scriptarray.h>
#include <utility>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <new>
#include <type_traits>

namespace ore::script {
namespace {
using Cell = PluginMapTools::Cell;
using Stroke = PluginMapTools::Stroke;

// Limit the work requested in a single native call. The script deadline can
// only stop the VM between calls. Coordinates outside a map are useful for
// drawing shapes that straddle its edges.
constexpr size_t MAX_CELLS = 1024 * 1024;
constexpr int MAX_COORDINATE = 1024 * 1024;

void constructCell(int x, int y, Cell* cell) {
  new (cell) Cell{x, y};
}

CScriptArray* scriptCells(const std::vector<Cell>& cells) {
  auto* type = asGetActiveContext()->GetEngine()->GetTypeInfoByDecl("array<MapCell>");
  auto* array = CScriptArray::Create(type, static_cast<asUINT>(cells.size()));
  if (array) {
    for (asUINT i = 0; i < array->GetSize(); ++i) {
      *static_cast<Cell*>(array->At(i)) = cells[i];
    }
  }

  return array;
}

// A script can retain a handle after a callback. Each call gets a fresh
// handle, detached before returning to the editor, even on cancellation.
class StrokeHandle {
public:
  explicit StrokeHandle(Stroke& stroke)
  : m_stroke(&stroke) {}

  void addRef() {
    ++m_references;
  }

  void release() {
    if (--m_references == 0) {
      delete this;
    }
  }

  void detach() {
    m_stroke = nullptr;
  }

  template <auto Field>
  auto get() const {
    using Value = decltype(m_stroke->*Field);
    return active() ? m_stroke->*Field : std::remove_reference_t<Value>{};
  }

  [[nodiscard]] int tileAt(int tileX, int tileY, int layer) const {
    return active() ? grid().tileAt(tileX, tileY, layer) : 0;
  }

  [[nodiscard]] bool hasShadow(int quarterX, int quarterY) const {
    return active() && grid().hasShadow(quarterX, quarterY);
  }

  void drawTile(int tileX, int tileY, int layer, int tile) {
    if (layer < 0 || layer >= TilePainter::skShadowLayer || tile < 0 || tile >= TileHelper::TILE_ID_MAX) {
      asGetActiveContext()->Abort();
      return;
    }

    write(tileX, tileY, layer, tile);
  }

  void setShadow(int quarterX, int quarterY, bool shadow) {
    if (!active() || quarterX < 0 || quarterY < 0) {
      return;
    }

    const int column = quarterX / 2;
    const int row = quarterY / 2;
    const auto bits = static_cast<unsigned>(tileAt(column, row, TilePainter::skShadowLayer));
    const unsigned mask = TilePainter::shadowBit(quarterX, quarterY);
    write(column, row, TilePainter::skShadowLayer, static_cast<int>(shadow ? bits | mask : bits & ~mask), mask);
  }

  void setRegion(int tileX, int tileY, int region) {
    if (!std::in_range<std::uint8_t>(region)) {
      asGetActiveContext()->Abort();
      return;
    }

    write(tileX, tileY, TilePainter::skRegionLayer, region);
  }

  [[nodiscard]] CScriptArray* flood(int tileX, int tileY) const {
    if (!active()) {
      return nullptr;
    }

    const auto map = grid();
    if (map.width <= 0 || map.height <= 0 || static_cast<std::size_t>(map.width) > MAX_CELLS / map.height) {
      return scriptCells({});
    }

    const auto plane = m_stroke->regionMode ? std::optional{TilePainter::skRegionLayer} : m_stroke->tileLayer;
    return scriptCells(map.floodCells(tileX, tileY, plane));
  }

  CScriptArray* rectangle(int x0, int y0, int x1, int y1) const {
    return validBounds(x0, y0, x1, y1) ? scriptCells(TilePainter::rectangleCells(x0, y0, x1, y1)) : nullptr;
  }

  CScriptArray* ellipse(int x0, int y0, int x1, int y1) const {
    return validBounds(x0, y0, x1, y1) ? scriptCells(TilePainter::ellipseCells(x0, y0, x1, y1)) : nullptr;
  }

  CScriptArray* line(int x0, int y0, int x1, int y1) const {
    return validBounds(x0, y0, x1, y1, true) ? scriptCells(TilePainter::lineCells(x0, y0, x1, y1)) : nullptr;
  }

  CScriptArray* selection(int x, int y) const {
    if (!active()) {
      return nullptr;
    }

    const int width = m_stroke->regionMode ? 1 : std::max(1, m_stroke->selectionWidth);
    const int height = m_stroke->regionMode ? 1 : std::max(1, m_stroke->selectionHeight);
    if (!validPoint(x, y) || width > MAX_COORDINATE || height > MAX_COORDINATE) {
      asGetActiveContext()->Abort();
      return nullptr;
    }

    return rectangle(x, y, x + width - 1, y + height - 1);
  }

  void clearPreview() {
    if (!active()) {
      return;
    }

    m_stroke->preview.clear();
    m_stroke->paintPreview = false;
  }

  void setPreview(const CScriptArray* cells) {
    clearPreview();
    if (m_stroke) {
      append(cells, m_stroke->preview);
    }
  }

  void setPaintPreview(const CScriptArray* cells, int x, int y) {
    if (!active() || !validateOrigin(x, y)) {
      return;
    }

    setPreview(cells);
    m_stroke->previewX = x;
    m_stroke->previewY = y;
    m_stroke->paintPreview = true;
  }

  void paint(const CScriptArray* cells, int x, int y) {
    if (!active() || !validateOrigin(x, y)) {
      return;
    }

    m_stroke->originX = x;
    m_stroke->originY = y;
    appendEdit(cells, false);
  }

  void erase(const CScriptArray* cells) {
    if (active()) {
      appendEdit(cells, true);
    }
  }

private:
  void write(int column, int row, int layer, int value, unsigned mask = 0) {
    if (!active() || column < 0 || row < 0 || column >= m_stroke->mapWidth || row >= m_stroke->mapHeight) {
      return;
    }

    const auto index = (static_cast<std::int64_t>(row) * m_stroke->mapWidth) + column;
    if (!m_stroke->writeTile || !std::in_range<int>(index) || !m_stroke->writeTile(static_cast<int>(index), layer, value, mask)) {
      asGetActiveContext()->Abort();
    }
  }

  [[nodiscard]] TilePainter::Grid grid() const {
    return {.width = m_stroke->mapWidth, .height = m_stroke->mapHeight, .read = m_stroke->readTile};
  }

  bool active() const {
    if (m_stroke) {
      return true;
    }

    asGetActiveContext()->Abort();
    return false;
  }

  static bool validPoint(int x, int y) {
    return x >= -MAX_COORDINATE && x <= MAX_COORDINATE && y >= -MAX_COORDINATE && y <= MAX_COORDINATE;
  }

  static bool validateOrigin(int x, int y) {
    if (validPoint(x, y)) {
      return true;
    }

    asGetActiveContext()->Abort();
    return false;
  }

  bool validBounds(int x0, int y0, int x1, int y1, bool lineOnly = false) const {
    if (!active() || !validateOrigin(x0, y0) || !validateOrigin(x1, y1)) {
      return false;
    }

    const uint64_t width = std::abs(x1 - x0) + 1;
    const uint64_t height = std::abs(y1 - y0) + 1;
    if ((lineOnly ? std::max(width, height) : width * height) <= MAX_CELLS) {
      return true;
    }

    asGetActiveContext()->Abort();
    return false;
  }

  void appendEdit(const CScriptArray* cells, bool removing) const {
    auto& output = removing ? m_stroke->erase : m_stroke->paint;
    const auto start = output.size();
    append(cells, output);
    m_stroke->eraseOrder.insert(m_stroke->eraseOrder.end(), output.size() - start, removing);
  }

  void append(const CScriptArray* cells, std::vector<Cell>& output) const {
    if (!cells) {
      return;
    }

    if (cells->GetSize() > MAX_CELLS - output.size()) {
      asGetActiveContext()->Abort();
      return;
    }

    for (asUINT index = 0; index < cells->GetSize(); ++index) {
      const auto& cell = *static_cast<const Cell*>(cells->At(index));
      if (cell.x >= 0 && cell.y >= 0 && cell.x < m_stroke->mapWidth && cell.y < m_stroke->mapHeight) {
        output.push_back(cell);
      }
    }
  }

  Stroke* m_stroke;
  std::atomic<int> m_references{1};
};

bool prepare(asIScriptContext* context, asIScriptObject* tool, const char* declaration) {
  if (!tool || !context) {
    return false;
  }

  auto* method = tool->GetObjectType()->GetMethodByDecl(declaration);
  return method && context->Prepare(method) >= 0 && context->SetObject(tool) >= 0;
}
} // namespace

void PluginMapTools::Stroke::clearResults() {
  preview.clear();
  paint.clear();
  erase.clear();
  eraseOrder.clear();
  previewX = previewY = originX = originY = 0;
  paintPreview = false;
}

PluginMapTools::~PluginMapTools() {
  clear();
}

void PluginMapTools::clear() {
  for (const auto& [id, tool] : m_tools) {
    tool->Release();
  }

  m_tools.clear();
}

asIScriptObject* PluginMapTools::find(std::string_view id) const {
  for (const auto& [key, tool] : m_tools) {
    if (key == id) {
      return tool;
    }
  }

  return nullptr;
}

std::vector<std::string> PluginMapTools::ids() const {
  std::vector<std::string> result;
  result.reserve(m_tools.size());
  for (const auto& [key, tool] : m_tools) {
    result.push_back(key);
  }

  return result;
}

void PluginMapTools::addMapTool(const std::string& id, asIScriptObject* tool) {
  // The incoming script handle transfers its reference to the registry.
  if (!tool) {
    return;
  }

  if (id.empty() || find(id)) {
    tool->Release();
    return;
  }

  m_tools.emplace_back(id, tool);
}

bool PluginMapTools::describe(asIScriptContext* context, std::string_view id, Tool& tool) const {
  auto* object = find(id);
  const auto read = [&](const char* declaration, auto& result) {
    if (!prepare(context, object, declaration) || context->Execute() != asEXECUTION_FINISHED) {
      return false;
    }

    if constexpr (std::is_same_v<decltype(result), bool&>) {
      result = context->GetReturnByte() != 0;
    } else {
      const auto* value = static_cast<const std::string*>(context->GetReturnObject());
      if (!value) {
        return false;
      }

      result = *value;
    }

    return true;
  };

  Tool next;
  next.id = id;
  if (!read("string name() const", next.name) || !read("string description() const", next.description) || !read("string icon() const", next.icon) || !read("string undoText() const", next.undoText) ||
      !read("bool needsSelection() const", next.needsSelection) || !read("bool usesQuarters() const", next.usesQuarters)) {
    return false;
  }

  if (next.name.empty()) {
    next.name = object->GetObjectType()->GetName();
  }

  tool = std::move(next);
  return true;
}

bool PluginMapTools::invoke(asIScriptContext* context, std::string_view id, Phase phase, Stroke& stroke) const {
  static constexpr std::array methods{"void begin(MapStroke@)", "void move(MapStroke@)", "void end(MapStroke@)", "void cancel(MapStroke@)", "void hover(MapStroke@)"};
  stroke.clearResults();
  const auto index = magic_enum::enum_index(phase).value_or(methods.size());
  if (index >= methods.size() || !prepare(context, find(id), methods[index])) {
    return false;
  }

  auto* handle = new StrokeHandle(stroke);
  const bool success = context->SetArgObject(0, handle) >= 0 && context->Execute() == asEXECUTION_FINISHED;
  handle->detach();
  handle->release();
  if (!success || phase == Phase::Cancel) {
    stroke.clearResults();
  }

  return success;
}

bool PluginMapTools::bind(asIScriptEngine* engine) {
  if (!engine || engine->RegisterObjectType("MapCell", sizeof(Cell), asOBJ_VALUE | asOBJ_POD | asOBJ_APP_CLASS_ALLINTS | asGetTypeTraits<Cell>()) < 0 ||
      engine->RegisterObjectProperty("MapCell", "int x", asOFFSET(Cell, x)) < 0 || engine->RegisterObjectProperty("MapCell", "int y", asOFFSET(Cell, y)) < 0 ||
      engine->RegisterObjectBehaviour("MapCell", asBEHAVE_CONSTRUCT, "void f(int x, int y)", asFUNCTION(constructCell), asCALL_CDECL_OBJLAST) < 0 ||
      engine->RegisterObjectType("MapStroke", 0, asOBJ_REF) < 0 || engine->RegisterObjectBehaviour("MapStroke", asBEHAVE_ADDREF, "void f()", asMETHOD(StrokeHandle, addRef), asCALL_THISCALL) < 0 ||
      engine->RegisterObjectBehaviour("MapStroke", asBEHAVE_RELEASE, "void f()", asMETHOD(StrokeHandle, release), asCALL_THISCALL) < 0) {
    return false;
  }

  const auto method = [engine](const char* declaration, auto function) {
    return engine->RegisterObjectMethod("MapStroke", declaration, asSMethodPtr<sizeof(function)>::Convert(function), asCALL_THISCALL) >= 0;
  };

  if (!method("int get_x() const property", &StrokeHandle::get<&Stroke::x>) || !method("int get_y() const property", &StrokeHandle::get<&Stroke::y>) ||
      !method("int get_startX() const property", &StrokeHandle::get<&Stroke::startX>) || !method("int get_startY() const property", &StrokeHandle::get<&Stroke::startY>) ||
      !method("int get_previousX() const property", &StrokeHandle::get<&Stroke::previousX>) || !method("int get_previousY() const property", &StrokeHandle::get<&Stroke::previousY>) ||
      !method("int get_quarterX() const property", &StrokeHandle::get<&Stroke::quarterX>) || !method("int get_quarterY() const property", &StrokeHandle::get<&Stroke::quarterY>) ||
      !method("int get_startQuarterX() const property", &StrokeHandle::get<&Stroke::startQuarterX>) || !method("int get_startQuarterY() const property", &StrokeHandle::get<&Stroke::startQuarterY>) ||
      !method("int get_previousQuarterX() const property", &StrokeHandle::get<&Stroke::previousQuarterX>) ||
      !method("int get_previousQuarterY() const property", &StrokeHandle::get<&Stroke::previousQuarterY>) || !method("int get_mapWidth() const property", &StrokeHandle::get<&Stroke::mapWidth>) ||
      !method("int get_mapHeight() const property", &StrokeHandle::get<&Stroke::mapHeight>) || !method("bool get_hasSelection() const property", &StrokeHandle::get<&Stroke::hasSelection>) ||
      !method("int get_selectionWidth() const property", &StrokeHandle::get<&Stroke::selectionWidth>) ||
      !method("int get_selectionHeight() const property", &StrokeHandle::get<&Stroke::selectionHeight>) || !method("bool get_regionMode() const property", &StrokeHandle::get<&Stroke::regionMode>) ||
      !method("int get_region() const property", &StrokeHandle::get<&Stroke::region>) || !method("int tileAt(int x, int y, int layer) const", &StrokeHandle::tileAt) ||
      !method("void drawTile(int x, int y, int layer, int tileId)", &StrokeHandle::drawTile) || !method("void setShadow(int quarterX, int quarterY, bool shadow)", &StrokeHandle::setShadow) ||
      !method("void setRegion(int x, int y, int region)", &StrokeHandle::setRegion) || !method("bool hasShadow(int quarterX, int quarterY) const", &StrokeHandle::hasShadow) ||
      !method("array<MapCell>@ floodCells(int x, int y) const", &StrokeHandle::flood) || !method("array<MapCell>@ rectangleCells(int x0, int y0, int x1, int y1) const", &StrokeHandle::rectangle) ||
      !method("array<MapCell>@ ellipseCells(int x0, int y0, int x1, int y1) const", &StrokeHandle::ellipse) ||
      !method("array<MapCell>@ lineCells(int x0, int y0, int x1, int y1) const", &StrokeHandle::line) || !method("array<MapCell>@ selectionCells(int x, int y) const", &StrokeHandle::selection) ||
      !method("void paint(const array<MapCell>@+ cells, int originX, int originY)", &StrokeHandle::paint) || !method("void erase(const array<MapCell>@+ cells)", &StrokeHandle::erase) ||
      !method("void setPreview(const array<MapCell>@+ cells)", &StrokeHandle::setPreview) ||
      !method("void setPaintPreview(const array<MapCell>@+ cells, int originX, int originY)", &StrokeHandle::setPaintPreview) || !method("void clearPreview()", &StrokeHandle::clearPreview)) {
    return false;
  }

  if (engine->RegisterInterface("IScriptableMapTool") < 0) {
    return false;
  }

  for (const char* declaration : {"string name() const", "string description() const", "string icon() const", "string undoText() const", "bool needsSelection() const", "bool usesQuarters() const",
                                  "void begin(MapStroke@ stroke)", "void move(MapStroke@ stroke)", "void end(MapStroke@ stroke)", "void cancel(MapStroke@ stroke)", "void hover(MapStroke@ stroke)"}) {
    if (engine->RegisterInterfaceMethod("IScriptableMapTool", declaration) < 0) {
      return false;
    }
  }

  if (engine->SetDefaultNamespace("editor") < 0) {
    return false;
  }

  const bool bound = engine->RegisterGlobalFunction("void addMapTool(const string &in id, IScriptableMapTool@ tool)", asMETHOD(PluginMapTools, addMapTool), asCALL_THISCALL_ASGLOBAL, this) >= 0;
  return engine->SetDefaultNamespace("") >= 0 && bound;
}
} // namespace ore::script
