#include "Editor/Scripting/ByteCodeStream.hpp"

#include <sha1.h>

#include <athena/Compression.hpp>

ByteCodeWriter::ByteCodeWriter(const std::string& filepath, const bool compress)
: FileWriter(filepath)
, m_compress(compress) {}

ByteCodeWriter::~ByteCodeWriter() {
  const auto data = m_writer.data();
  const auto length = static_cast<uint32_t>(m_writer.length());
  writeUint32Big('ASC\0');
  writeUint32Little(length);

  if (m_compress && length > 0) {
    // zlib's worst case is a little larger than what it's given
    const uint32_t capacity = length + length / 8 + length / 64 + 64;
    std::unique_ptr<uint8_t[]> compressed(new uint8_t[capacity]);
    const int32_t compressedLength = athena::io::Compression::compressZlib(data, length, compressed.get(), capacity);
    // Kept only if it's smaller. The compressed length is stored as it is; the reader pads it to 32 bytes itself.
    if (compressedLength > 0 && static_cast<uint32_t>(compressedLength) < length) {
      writeUint32Little(static_cast<uint32_t>(compressedLength));
      writeData(compressed.get(), static_cast<uint32_t>(compressedLength));
      return;
    }
  }

  // A compressed length of 0 says the data isn't compressed
  writeUint32Little(0);
  writeData(data, length);
}

void ByteCodeWriter::writeData(const uint8_t* data, const uint32_t length) {
  const auto paddedLength = ROUND_UP_32(length);
  std::unique_ptr<uint8_t[]> padded(new uint8_t[paddedLength]);
  athena::utility::fillRandom(padded.get(), paddedLength);
  memcpy(padded.get(), data, length);
  std::unique_ptr<uint8_t[]> sha1(getSha1(padded.get(), paddedLength));
  FileWriter::writeUBytes(sha1.get(), 20);
  FileWriter::writeUBytes(padded.get(), paddedLength);
}

int ByteCodeWriter::Write(const void* ptr, const asUINT size) {
  if (!size)
    return asERROR;

  m_writer.writeUBytes(static_cast<const uint8_t*>(ptr), size);
  return asSUCCESS;
}

int ByteCodeWriter::Read(void* ptr, asUINT size) { return asNOT_SUPPORTED; }

ByteCodeReader::ByteCodeReader(const std::string& filepath)
: FileReader(filepath)
, m_reader(new uint8_t[1], 1, true) {
  auto magic = readUint32Big();
  if (magic != 'ASC\0') {
    setError();
    return;
  }

  auto uncompLen = readUint32Little();
  auto compLen = readUint32Little();
  auto sha1Hash = readUBytes(20);
  uint32_t realLen = 0;
  if (compLen != 0) {
    realLen = ROUND_UP_32(compLen);
  } else {
    realLen = ROUND_UP_32(uncompLen);
  }

  std::unique_ptr<uint8_t[]> data(new uint8_t[realLen]);
  FileReader::readUBytesToBuf(data.get(), realLen);
  std::unique_ptr<uint8_t[]> calculatedHash(getSha1(data.get(), realLen));

  if (memcmp(sha1Hash.get(), calculatedHash.get(), 20) != 0) {
    setError();
    return;
  }

  if (compLen != 0) {
    std::unique_ptr<uint8_t[]> byteCode(new uint8_t[uncompLen]);
    if (const auto outSize = athena::io::Compression::decompressZlib(data.get(), compLen, byteCode.get(), uncompLen); outSize != static_cast<int32_t>(uncompLen)) {
      setError();
      return;
    }
    m_reader.setData(byteCode.release(), uncompLen, true);
  } else {
    m_reader.setData(data.release(), uncompLen, true);
  }
}

int ByteCodeReader::Write(const void* ptr, asUINT size) { return asNOT_SUPPORTED; }

int ByteCodeReader::Read(void* ptr, const asUINT size) {
  if (!size || m_hasError) {
    return asERROR;
  }

  m_reader.readUBytesToBuf(ptr, size);
  return asSUCCESS;
}
