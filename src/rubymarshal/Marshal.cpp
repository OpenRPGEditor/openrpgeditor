#include "rubymarshal/Marshal.hpp"

#include <bit>
#include <utility>

namespace rubymarshal {
namespace {
constexpr size_t MaxNodes = 1'000'000;
constexpr size_t MaxDepth = 128;
constexpr size_t MaxBytes = 128u << 20;

class Reader {
public:
  explicit Reader(std::span<const uint8_t> input)
  : m_input(input) {}

  Document read() {
    if (m_input.size() > MaxBytes)
      fail("Marshal input exceeds size limit");
    else if (byte() != 4 || byte() != 8)
      fail("Expected Marshal 4.8");
    else {
      m_doc.root = value(0);
      if (m_doc.offset != m_input.size())
        fail("Trailing bytes");
    }
    if (!m_doc.error.empty())
      m_doc.values.clear();
    return std::move(m_doc);
  }

private:
  Index fail(const char* message) {
    if (m_doc.error.empty())
      m_doc.error = message;
    return 0;
  }

  uint8_t byte() {
    if (m_doc.offset == m_input.size()) {
      fail("Truncated Marshal stream");
      return 0;
    }
    return m_input[m_doc.offset++];
  }

  int64_t integer() {
    const int tag = std::bit_cast<int8_t>(byte());
    if (tag == 0)
      return 0;
    if (tag > 4 || tag < -4)
      return tag > 0 ? tag - 5 : tag + 5;
    const int count = tag < 0 ? -tag : tag;
    int64_t result = tag < 0 ? -(int64_t{1} << (count * 8)) : 0;
    for (int i = 0; i < count; ++i)
      result += int64_t{byte()} << (i * 8);
    return result;
  }

  size_t length(size_t stride = 1) {
    const auto count = integer();
    if (count < 0 || size_t(count) > (m_input.size() - m_doc.offset) / stride)
      return fail("Invalid Marshal length");
    return size_t(count) * stride;
  }

  std::string bytes(size_t stride = 1) {
    const auto size = length(stride);
    const auto data = m_input.subspan(m_doc.offset, size);
    m_doc.offset += size;
    return {reinterpret_cast<const char*>(data.data()), size};
  }

  void entries(Index index, size_t count, size_t depth, bool attributes = false) {
    for (size_t i = 0; i < count && m_doc.error.empty(); ++i) {
      const auto child = value(depth + 1);
      // Recursion can reallocate the arena.
      auto& owner = m_doc.values[index];
      (attributes ? owner.attributes : owner.entries).push_back(child);
    }
  }

  Index value(size_t depth) {
    if (depth > MaxDepth || ++m_count > MaxNodes)
      return fail("Marshal nesting or item limit exceeded");
    const auto tag = byte();
    if (tag == '@' || tag == ';') {
      const auto& table = tag == '@' ? m_objects : m_symbols;
      const auto id = integer();
      if (id < 0 || size_t(id) >= table.size())
        return fail("Invalid Marshal reference");
      return table[id];
    }
    if (tag == 'I') {
      const auto wrapped = value(depth + 1);
      if (m_doc.error.empty())
        entries(wrapped, length(2), depth, true);
      return wrapped;
    }
    const auto index = Index(m_doc.values.size());
    auto& node = m_doc.values.emplace_back();
    switch (tag) {
    case '0':
      return index;
    case 'T':
    case 'F':
      node.kind = Kind::Boolean;
      node.number = tag == 'T';
      return index;
    case 'i':
      node.kind = Kind::Integer;
      node.number = integer();
      return index;
    case ':':
      node.kind = Kind::Symbol;
      node.bytes = bytes();
      m_symbols.push_back(index);
      return index;
    }
    m_objects.push_back(index);
    switch (tag) {
    case '"':
    case 'f':
      node.kind = tag == '"' ? Kind::String : Kind::Float;
      node.bytes = bytes();
      break;
    case 'l': {
      node.kind = Kind::Bignum;
      const auto sign = byte();
      if (sign != '+' && sign != '-')
        return fail("Invalid bignum sign");
      node.number = sign == '-' ? -1 : 1;
      node.bytes = bytes(2);
      break;
    }
    case '[':
    case '{':
      node.kind = tag == '[' ? Kind::Array : Kind::Hash;
      entries(index, length(tag == '[' ? 1 : 2), depth);
      break;
    case 'S':
    case 'o':
    case 'u': {
      node.kind = tag == 'o' ? Kind::Object : tag == 'S' ? Kind::Struct : Kind::UserData;
      const auto symbol = value(depth + 1);
      if (!m_doc.error.empty() || m_doc.values[symbol].kind != Kind::Symbol)
        return fail("Expected a class symbol");
      const auto& name = m_doc.values[symbol].bytes;
      if (name.size() > 1024 || (m_names += name.size()) > MaxBytes)
        return fail("Marshal class name limit exceeded");
      m_doc.values[index].name = name;
      if (tag == 'u')
        m_doc.values[index].bytes = bytes();
      else
        entries(index, length(2), depth);
      break;
    }
    default:
      return fail("Unsupported Marshal tag");
    }
    return index;
  }

  std::span<const uint8_t> m_input;
  Document m_doc;
  std::vector<Index> m_symbols;
  std::vector<Index> m_objects;
  size_t m_count{};
  size_t m_names{};
};
} // namespace

Document read(std::span<const uint8_t> data) { return Reader(data).read(); }
} // namespace rubymarshal
