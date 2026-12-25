#include "Converter.hpp"
#include "rubymarshal/Marshal.hpp"

#include <bit>
#include <charconv>
#include <format>
#include <fstream>

namespace ore::script {
namespace {

Json binary(const std::string& bytes) {
  constexpr char digits[] = "0123456789abcdef";
  std::string hex;
  hex.reserve(bytes.size() * 2);
  for (const unsigned char c : bytes) {
    hex += digits[c >> 4];
    hex += digits[c & 15];
  }

  return Json{{"$hex", std::move(hex)}};
}

uint32_t word(const std::string& bytes, size_t offset) {
  uint32_t value{};
  for (unsigned i = 0; i < 4; ++i) {
    value |= uint32_t(uint8_t(bytes[offset + i])) << (8 * i);
  }

  return value;
}

struct Decoder {
  const rubymarshal::Document& document;
  std::vector<bool> active;
  size_t remaining = 1'000'000;
  size_t bytesLeft = 128u << 20;
  std::string error;

  Json decode(rubymarshal::Index index, unsigned depth = 0) {
    const auto& node = document.values[index];
    if (depth > 128 || !remaining || node.bytes.size() > bytesLeft || active[index]) {
      error = "Recursive or oversized Marshal conversion";
      return {};
    }

    --remaining;
    bytesLeft -= node.bytes.size();
    switch (node.kind) {
    case rubymarshal::Kind::Nil:
      return nullptr;
    case rubymarshal::Kind::Boolean:
      return node.number != 0;
    case rubymarshal::Kind::Integer:
      return node.number;
    case rubymarshal::Kind::String:
    case rubymarshal::Kind::Symbol: {
      const Json text = node.bytes;
      if (text.dump(-1, ' ', false, Json::error_handler_t::ignore) != text.dump(-1, ' ', false, Json::error_handler_t::replace)) {
        return binary(node.bytes);
      }

      return text;
    }
    case rubymarshal::Kind::Float: {
      double value{};
      const auto [end, ec] = std::from_chars(node.bytes.data(), node.bytes.data() + node.bytes.size(), value);
      if (ec == std::errc{} && std::isfinite(value) && (end == node.bytes.data() + node.bytes.size() || *end == 0)) {
        return value;
      }

      return binary(node.bytes);
    }
    case rubymarshal::Kind::Bignum:
      return Json{{"sign", node.number}, {"magnitude", binary(node.bytes)}};
    case rubymarshal::Kind::UserData: {
      const auto& data = node.bytes;
      if (node.name == "Table" && data.size() >= 20 && (data.size() - 20) % 2 == 0 && word(data, 16) == (data.size() - 20) / 2) {
        const auto count = word(data, 16);
        if (count > remaining) {
          error = "Table exceeds item limit";
          return {};
        }

        remaining -= count;
        Json cells = Json::array();
        for (size_t i = 20; i < data.size(); i += 2) {
          cells.push_back(int16_t(uint8_t(data[i]) | (uint8_t(data[i + 1]) << 8)));
        }

        return Json{{"$type", "Table"}, {"x", word(data, 4)}, {"y", word(data, 8)}, {"z", word(data, 12)}, {"cells", std::move(cells)}};
      }

      if ((node.name == "Color" || node.name == "Tone") && data.size() == 32) {
        Json channels = Json::array();
        for (size_t i = 0; i < 32; i += 8) {
          channels.push_back(std::bit_cast<double>(uint64_t(word(data, i)) | (uint64_t(word(data, i + 4)) << 32)));
        }

        return Json{{"$type", node.name}, {"channels", std::move(channels)}};
      }

      return Json{{"$type", node.name}, {"data", binary(data)}};
    }
    default:
      break;
    }

    active[index] = true;
    Json out = node.kind == rubymarshal::Kind::Array ? Json::array() : Json::object();
    for (size_t i = 0; i < node.entries.size() && error.empty(); ++i) {
      auto item = decode(node.entries[i], depth + 1);
      if (node.kind == rubymarshal::Kind::Array) {
        out.push_back(std::move(item));
        continue;
      }

      auto key = item.is_string() ? item.get<std::string>() : item.dump();
      if (node.kind != rubymarshal::Kind::Hash && key.starts_with('@')) {
        key.erase(0, 1);
      }

      if (key == "$type" || out.contains(key)) {
        error = "Ambiguous Marshal field name";
        break;
      }

      out[key] = decode(node.entries[++i], depth + 1);
    }

    active[index] = false;
    if (!node.name.empty()) {
      out["$type"] = node.name;
    }

    return out;
  }
};
} // namespace

Conversion readMarshal(const std::filesystem::path& path) {
  std::ifstream file(path, std::ios::binary | std::ios::ate);
  const auto size = file.tellg();
  if (!file || size <= 0 || size > (128u << 20)) {
    return {{}, "Missing, empty or oversized Marshal file"};
  }

  std::vector<uint8_t> bytes(static_cast<size_t>(size));
  if (!file.seekg(0).read(reinterpret_cast<char*>(bytes.data()), size)) {
    return {{}, "Could not read Marshal file"};
  }

  const auto document = rubymarshal::read(bytes);
  if (!document) {
    return {{}, std::format("{} at byte {}", document.error, document.offset)};
  }

  Decoder decoder{document, std::vector<bool>(document.values.size())};
  auto data = decoder.decode(document.root);
  return {std::move(data), std::move(decoder.error)};
}
} // namespace ore::script
