// MFile: MED's file class (0x461D30..0x462CA0, 44 bytes in MED.exe).
//
// MED opened files with mmioOpen and had two memory modes:
//  * memory read  (+8 buffer non-null): read / seek / tell work on a buffer
//    of the whole file instead of the mmio handle;
//  * memory write (+24): write() appends into a GlobalAlloc buffer grown in
//    64 KB steps (or to the needed size when larger).
// Here the file handle is a std::fstream and both buffers are
// std::vector<uint8_t>.
//
// Every typed read/write is a fixed width; "BE" ones swap bytes, "LE" ones
// are MED's native (x86) order. Decompiled code (and symbols.json protos)
// call the same object FileReader, FileWriter or Stream: they are all MFile.
//
// Errors (as MED): a failed read throws OM_Error_File(loadStr(228), name),
// a read of 0 bytes at end of file throws OM_EOF, a failed write
// OM_Error_File(229) (memory write: 232, and sets `error`), a failed seek
// OM_Error_File(230). Note MED's file-mode read only throws OM_EOF when
// mmioRead returned 0; a short (partial) read is not an error. Memory-mode
// read does no bounds check at all in MED (memcpy past the end); the port
// must not read out of bounds: throw OM_EOF there.
//
// readStruct / writeStruct take a format string of one letter per field:
// 'B'/'C' 1 byte, 'W'/'S' 2 bytes, 'L'/'U' 4 bytes, big-endian on disk,
// native in memory, packed with no padding (other letters are skipped and
// consume nothing). The destination must be laid out exactly so
// (#pragma pack(1) structs or byte arrays).
#pragma once

#include <cstdint>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace med {

class MFile {
public:
    // 0x462CA0 (body hidden by Armadillo int3 nanomites; arguments from the
    // 16 call sites): MFile(path, write, arg3, arg4). arg3 and arg4 are 0 at
    // every call but MmdSaver::saveMMD3 (0x4A08F0, its own arguments) and the
    // .vstfx companion writer (arg4 = 1). The meaning of arg3/arg4 is not
    // recovered: one of them selects memory-write mode (+24).
    MFile(const std::string& path, bool write, bool arg3 = false, bool arg4 = false);
    // Port: a reader over bytes already in memory (memory-read mode).
    MFile(std::vector<uint8_t> data, std::string name);
    // 0x461D30 (hidden by nanomites): closes the file; a memory-write file
    // is flushed to disk here (assumed: see notes).
    ~MFile();

    MFile(const MFile&) = delete;
    MFile& operator=(const MFile&) = delete;

    // ---- writing
    // 0x461F20
    void write(const void* data, int32_t len);
    // 0x4621A0
    void writeBE16(uint16_t v);
    // 0x4621C0
    void writeBE16s(int16_t v);
    // 0x4621E0
    void writeU8(uint8_t v);
    // 0x4621F0
    void writeLE16(uint16_t v);
    // 0x462200
    void writeLE16s(int16_t v);
    // 0x462210
    void writeLE32(uint32_t v);
    // 0x462220
    void writeLE32s(int32_t v);
    // 0x462230
    void writeS8(int8_t v);
    // 0x462240: strlen bytes, no terminating NUL.
    void writeString(std::string_view s);
    // 0x462270
    void writeBE32(uint32_t v);
    // 0x462BC0
    void writeStruct(const void* src, const char* fmt);

    // ---- position
    // 0x462050
    void seek(int32_t pos);
    // 0x4620C0
    void skip(int32_t delta);
    // 0x462130
    void seekEnd();
    // 0x4622A0
    int32_t tell();
    // 0x462300: tell, seekEnd, tell, seek back.
    int32_t getSize();

    // ---- reading
    // 0x462810
    void read(void* dst, int32_t len);
    // 0x464300 / 0x483220 / 0x46BB20 (three identical copies): reads
    // v.size() bytes into v.
    void read(std::vector<char>& v);
    // 0x4628B0
    void readBE32(int32_t& out);
    // 0x4628F0
    uint16_t readBE16();
    // 0x462910
    int16_t readBE16s();
    // 0x462930
    uint8_t readU8();
    // 0x462950
    int8_t readS8();
    // 0x462970
    uint32_t readBE32();
    // 0x4629B0
    uint32_t readLE32();
    // 0x4629D0
    int32_t readLE32s();
    // 0x4629F0
    int16_t readLE16();
    // 0x462A10
    int32_t readBE32s();
    // 0x462A50
    void readStruct(void* dst, const char* fmt);

    // ---- accessors
    const std::string& fileName() const { return fileName_; }
    bool error() const { return error_; }
    bool isMemoryWrite() const { return memWriteMode_; }
    // Port: the bytes written in memory-write mode (size memWriteSize).
    const std::vector<uint8_t>& memoryData() const { return memWriteBuf_; }

private:
    std::fstream file_;                  // +0  HMMIO mmio
    std::string fileName_;               // +4  const char* (OM_Error_File's file name)
    std::vector<uint8_t> memReadBuf_;    // +8  uint8_t* memReadBuf (non-null = memory read)
    int32_t memReadPos_ = 0;             // +12
    [[maybe_unused]] int32_t unk16_ = 0; // +16 never seen used
    int32_t memReadSize_ = 0;            // +20
    bool memWriteMode_ = false;          // +24
    bool error_ = false;                 // +25 set when the memory-write buffer cannot grow
    std::vector<uint8_t> memWriteBuf_;   // +28 HGLOBAL memWriteHandle, +32 memWriteAlloc (= capacity)
    int32_t memWriteSize_ = 0;           // +36
    int32_t memWritePos_ = 0;            // +40
    bool memRead_ = false;               // port: MED tested the +8 pointer
    [[maybe_unused]] bool write_ = false;  // port: opened for writing
};

} // namespace med
