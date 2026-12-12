#pragma once

#include <angelscript.h>
#include <athena/FileReader.hpp>
#include <athena/FileWriter.hpp>
#include <athena/MemoryReader.hpp>
#include <athena/MemoryWriter.hpp>

/**
 * Writes a module's bytecode to a file when it goes: a header, a SHA-1 of the data, and the data padded to 32 bytes.
 * With @p compress the data is compressed with zlib, unless that doesn't make it smaller. ByteCodeReader reads either.
 */
class ByteCodeWriter final : public athena::io::FileWriter, public asIBinaryStream {
public:
  explicit ByteCodeWriter(const std::string& filepath, bool compress = false);
  ~ByteCodeWriter() override;
  int Read(void* ptr, asUINT size) override;
  int Write(const void* ptr, asUINT size) override;

private:
  // The data padded to 32 bytes with random bytes, after its SHA-1
  void writeData(const uint8_t* data, uint32_t length);

  athena::io::MemoryCopyWriter m_writer;
  bool m_compress;
};

class ByteCodeReader final : public athena::io::FileReader, public asIBinaryStream {
public:
  explicit ByteCodeReader(const std::string& filepath);
  int Read(void* ptr, asUINT size) override;
  int Write(const void* ptr, asUINT size) override;

private:
  athena::io::MemoryReader m_reader;
};
