#include "Converter.hpp"

#include <lcf/ldb/reader.h>
#include <lcf/lmt/reader.h>
#include <lcf/lmu/reader.h>
#include <lcf/lsd/reader.h>
#include <lcf/reader_util.h>
#include <pugixml.hpp>

#include <filesystem>
#include <fstream>
#include <sstream>

namespace ore::script {
namespace {
// liblcf exposes its complete record schema through its stream writer.
// The intermediate stream never goes to disk or across the script boundary.
Json record(pugi::xml_node node) {
  Json data{{"$type", node.name()}};
  if (auto id = node.attribute("id")) {
    data["id"] = id.as_int();
  }

  for (const auto field : node.children()) {
    const std::string name = field.name();
    const auto first = field.first_child();
    if (first.type() == pugi::node_element) {
      if (first.attribute("id") || first.next_sibling() || name == "event_commands" || name == "move_commands" || name == "pages" || name == "events") {
        auto& list = data[name] = Json::array();
        for (const auto item : field.children()) {
          list.push_back(record(item));
        }
      } else {
        data[name] = record(first);
      }
    } else if (name == "parameters" && std::string_view(node.name()) == "EventCommand") {
      auto& args = data[name] = Json::array();
      std::istringstream input(field.child_value());
      for (int value; input >> value;) {
        args.push_back(value);
      }
    } else if (name == "event_commands" || name == "move_commands" || name == "pages" || name == "events") {
      data[name] = Json::array();
    } else {
      data[name] = field.child_value();
    }
  }

  return data;
}
} // namespace

Conversion readLcf(const std::filesystem::path& path, std::string_view encoding, bool is2003, std::string* usedEncoding) {
  const auto engine = is2003 ? lcf::EngineVersion::e2k3 : lcf::EngineVersion::e2k;
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    return {{}, "Cannot read LCF file"};
  }

  auto ext = path.extension().string();
  std::ranges::transform(ext, ext.begin(), [](unsigned char c) {
    return char(std::tolower(c));
  });

  std::string detected;
  if (encoding.empty()) {
    std::ifstream database(ext == ".ldb" ? path : path.parent_path() / "RPG_RT.ldb", std::ios::binary);
    if (database) {
      if (auto source = lcf::LDB_Reader::Load(database)) {
        detected = lcf::ReaderUtil::DetectEncoding(*source);
      }
    }

    encoding = detected.empty() ? std::string_view("windows-1252") : std::string_view(detected);
  }

  std::ostringstream stream;
  bool saved = false;
  if (ext == ".lmu") {
    auto map = lcf::LMU_Reader::Load(file, encoding);
    saved = map && lcf::LMU_Reader::SaveXml(stream, *map, engine);
  } else if (ext == ".ldb") {
    auto db = lcf::LDB_Reader::Load(file, encoding);
    saved = db && lcf::LDB_Reader::SaveXml(stream, *db);
  } else if (ext == ".lmt") {
    auto tree = lcf::LMT_Reader::Load(file, encoding);
    saved = tree && lcf::LMT_Reader::SaveXml(stream, *tree, engine);
  } else if (ext == ".lsd") {
    auto save = lcf::LSD_Reader::Load(file, encoding);
    saved = save && lcf::LSD_Reader::SaveXml(stream, *save, engine);
  }

  pugi::xml_document doc;
  if (!saved || !doc.load_buffer(stream.view().data(), stream.view().size(), pugi::parse_default | pugi::parse_ws_pcdata_single)) {
    return {{}, "Could not decode LCF data"};
  }

  if (usedEncoding != nullptr) {
    *usedEncoding = encoding;
  }

  return {record(doc.document_element().first_child()), {}};
}
} // namespace ore::script
