/**
 * bgcode_decoder.h - Turn Prusa binary G-code (.bgcode) into plain G-code as it arrives
 *
 * A .bgcode file is a 10-byte header followed by blocks: metadata, thumbnails,
 * then G-code. Each G-code block is MeatPack-encoded and then
 * heatshrink-compressed. Only the G-code blocks are decoded. The others are
 * checked and skipped.
 * Format: https://github.com/prusa3d/libbgcode/blob/main/doc/specifications.md
 *
 * Give the file to write() in pieces of any size. The decoded G-code is handed
 * to the sink function. Nothing here depends on Arduino, so it can be built
 * and tested on a PC.
 */
#pragma once

#include <stdint.h>
#include <stddef.h>

class BGCodeDecoder {
public:
  // Called with decoded G-code. Return false to stop (the decoder then reports an error).
  typedef bool (*sink_t)(const uint8_t *data, size_t len);

  // Start a new file. Any earlier state is dropped.
  void begin(sink_t sink);

  // Decode the next part of the file. Return false on an error; see error().
  bool write(const uint8_t *data, size_t len);

  // Call after the last write(). Return true if the file was complete and held G-code.
  bool end();

  // Free the decompression buffers. begin() and end() also do this.
  void release();

  // Why write() or end() returned false, or nullptr
  const char* error() const { return err; }

  // True if the name ends in ".bgcode"
  static bool isBGCodeName(const char *name);

private:
  enum State : uint8_t { FILE_HEADER, BLOCK_HEADER, BLOCK_SIZE, BLOCK_PARAMS, BLOCK_DATA, BLOCK_CRC };

  sink_t sink;
  const char *err;
  State state;

  uint8_t hdr[12];          // Bytes of the header, parameters or checksum being collected
  uint8_t hdrLen, hdrNeed;

  bool hasCrc, sawGcode;
  uint32_t crc;

  uint16_t type, compression, encoding;
  uint32_t usize,           // Size of the block's data when decompressed
           dataLeft,        // Bytes of the block's data still to come
           decoded;         // Decompressed bytes so far in this block

  void *hsd;                // The heatshrink decompressor, when one is allocated
  uint8_t hsdWindow;        // Window bits the decompressor was made for

  // MeatPack
  bool mpActive, mpNoSpaces, mpCmdNext;
  uint8_t mpFFCount, mpLiterals, mpSecond,
          mpLast;         // Last character written in this block, 0 at its start
  bool mpGLine;             // In a G command, where parameters get a space before them

  uint8_t out[256];
  uint16_t outLen;

  bool fail(const char *msg);
  bool collect(const uint8_t *&data, size_t &len);
  bool startBlock();
  bool blockData(const uint8_t *data, size_t len);
  bool decompressed(const uint8_t *data, size_t len);
  bool endBlock();
  void mpReset();
  bool mpByte(uint8_t c);
  bool mpUnpack(uint8_t c);
  bool mpOut(uint8_t c);
  bool emit(uint8_t c);
  bool flush();
};
