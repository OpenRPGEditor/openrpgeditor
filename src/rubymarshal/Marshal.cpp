#include "rubymarshal/Marshal.hpp"

#include <bit>
#include <utility>

namespace rubymarshal {
namespace {
constexpr size_t MAX_ITEMS = 1'000'000;
constexpr size_t MAX_DEPTH = 128;
constexpr size_t MAX_BYTES = 128u << 20;
constexpr size_t MAX_CLASS_NAME = 1024;

class Reader {
public:
  explicit Reader(std::span<const uint8_t> input)
  : m_input(input) {}

  Document read() {
    if (m_input.size() > MAX_BYTES) {
      fail("Marshal input exceeds size limit");
    } else if (readByte() != 4 || readByte() != 8) {
      fail("Expected Marshal 4.8");
    } else {
      m_document.root = readValue(0);
      if (!failed() && remaining() != 0) {
        fail("Trailing bytes");
      }
    }

    if (failed()) {
      m_document.root = 0;
      m_document.values.clear();
    }

    return std::move(m_document);
  }

private:
  [[nodiscard]] bool failed() const {
    return !m_document.error.empty();
  }

  [[nodiscard]] size_t remaining() const {
    return m_input.size() - m_document.offset;
  }

  Index fail(const char* message) {
    if (!failed()) {
      m_document.error = message;
    }

    return 0;
  }

  uint8_t readByte() {
    if (remaining() == 0) {
      fail("Truncated Marshal stream");
      return 0;
    }

    return m_input[m_document.offset++];
  }

  int64_t readPackedInteger() {
    // A signed prefix outside [-4, 4] stores a small integer directly.
    // Otherwise its magnitude counts little-endian bytes and its sign
    // determines how the result is extended beyond those bytes.
    const int prefix = std::bit_cast<int8_t>(readByte());
    if (prefix > 4) {
      return prefix - 5;
    }

    if (prefix < -4) {
      return prefix + 5;
    }

    const int byteCount = prefix < 0 ? -prefix : prefix;
    int64_t result = 0;
    for (int i = 0; i < byteCount; ++i) {
      result |= int64_t{readByte()} << (i * 8);
    }

    if (prefix < 0) {
      result -= int64_t{1} << (byteCount * 8);
    }

    return result;
  }

  size_t readLength(size_t width) {
    const auto count = readPackedInteger();
    if (count < 0 || static_cast<size_t>(count) > remaining() / width) {
      return fail("Invalid Marshal length");
    }

    return static_cast<size_t>(count) * width;
  }

  std::string readBytes(size_t width = 1) {
    const auto length = readLength(width);
    const auto bytes = m_input.subspan(m_document.offset, length);
    m_document.offset += length;
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
  }

  Index readReference(const std::vector<Index>& table) {
    const auto id = readPackedInteger();
    if (id < 0 || static_cast<size_t>(id) >= table.size()) {
      return fail("Invalid Marshal reference");
    }

    return table[static_cast<size_t>(id)];
  }

  Index addValue(Kind kind) {
    const auto index = static_cast<Index>(m_document.values.size());
    m_document.values.emplace_back().kind = kind;
    return index;
  }

  Index addObject(Kind kind) {
    // Register before reading children so a reference can point to its parent.
    const auto index = addValue(kind);
    m_objects.push_back(index);
    return index;
  }

  std::vector<Index> readEntries(size_t depth, size_t width) {
    const auto count = readLength(width);
    std::vector<Index> entries;
    if (count > MAX_ITEMS - m_itemsRead) {
      fail("Marshal nesting or item limit exceeded");
      return entries;
    }

    // Build separately because reading a child may relocate the value arena.
    // Nested lengths are untrusted. Grow as we consume actual items.
    for (size_t i = 0; i < count && !failed(); ++i) {
      entries.push_back(readValue(depth + 1));
    }

    return entries;
  }

  Index readAttributes(size_t depth) {
    const auto wrapped = readValue(depth + 1);
    if (failed()) {
      return 0;
    }

    auto attributes = readEntries(depth, 2);
    auto& destination = m_document.values[wrapped].attributes;
    if (destination.empty()) {
      destination = std::move(attributes);
    } else {
      destination.insert(destination.end(), attributes.begin(), attributes.end());
    }

    return wrapped;
  }

  Index readCollection(Kind kind, size_t depth) {
    const auto index = addObject(kind);
    auto entries = readEntries(depth, kind == Kind::Hash ? 2 : 1);
    m_document.values[index].entries = std::move(entries);
    return index;
  }

  Index readInstance(Kind kind, size_t depth) {
    const auto index = addObject(kind);
    const auto symbol = readValue(depth + 1);
    if (failed() || m_document.values[symbol].kind != Kind::Symbol) {
      return fail("Expected a class symbol");
    }

    const auto& name = m_document.values[symbol].bytes;
    if (name.size() > MAX_CLASS_NAME || name.size() > MAX_BYTES - m_classNameBytes) {
      return fail("Marshal class name limit exceeded");
    }

    m_classNameBytes += name.size();
    m_document.values[index].name = name;

    if (kind == Kind::UserData) {
      m_document.values[index].bytes = readBytes();
    } else {
      auto fields = readEntries(depth, 2);
      m_document.values[index].entries = std::move(fields);
    }

    return index;
  }

  Index readBignum() {
    const auto sign = readByte();
    if (sign != '+' && sign != '-') {
      return fail("Invalid bignum sign");
    }

    const auto index = addObject(Kind::Bignum);
    auto& value = m_document.values[index];
    value.number = sign == '-' ? -1 : 1;
    value.bytes = readBytes(2); // Magnitude length is in 16-bit words.
    return index;
  }

  Index readValue(size_t depth) {
    if (depth > MAX_DEPTH || m_itemsRead == MAX_ITEMS) {
      return fail("Marshal nesting or item limit exceeded");
    }

    ++m_itemsRead;

    const auto tag = readByte();
    switch (tag) {
    case '0':
      return addValue(Kind::Nil);
    case 'T':
    case 'F': {
      const auto index = addValue(Kind::Boolean);
      m_document.values[index].number = tag == 'T';
      return index;
    }
    case 'i': {
      const auto index = addValue(Kind::Integer);
      m_document.values[index].number = readPackedInteger();
      return index;
    }
    case ':': {
      const auto index = addValue(Kind::Symbol);
      m_document.values[index].bytes = readBytes();
      m_symbols.push_back(index);
      return index;
    }
    case ';':
      return readReference(m_symbols);
    case '@':
      return readReference(m_objects);
    case 'I':
      return readAttributes(depth);
    case '"':
    case 'f': {
      const auto index = addObject(tag == '"' ? Kind::String : Kind::Float);
      m_document.values[index].bytes = readBytes();
      return index;
    }
    case 'l':
      return readBignum();
    case '[':
      return readCollection(Kind::Array, depth);
    case '{':
      return readCollection(Kind::Hash, depth);
    case 'S':
      return readInstance(Kind::Struct, depth);
    case 'o':
      return readInstance(Kind::Object, depth);
    case 'u':
      return readInstance(Kind::UserData, depth);
    default:
      return fail("Unsupported Marshal tag");
    }
  }

  std::span<const uint8_t> m_input;
  Document m_document;
  std::vector<Index> m_symbols;
  std::vector<Index> m_objects;
  size_t m_itemsRead{};
  size_t m_classNameBytes{};
};
} // namespace

Document read(std::span<const uint8_t> data) {
  return Reader(data).read();
}
} // namespace rubymarshal
