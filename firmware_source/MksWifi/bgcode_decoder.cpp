/**
 * bgcode_decoder.cpp - Turn Prusa binary G-code (.bgcode) into plain G-code as it arrives
 *
 * See bgcode_decoder.h.
 */

#include "bgcode_decoder.h"

#include <string.h>

extern "C" {
  #include "heatshrink_decoder.h"
}

#define BGC_FILE_HEADER_SIZE 10
#define BGC_VERSION 1

enum { BGC_CHECKSUM_NONE, BGC_CHECKSUM_CRC32 };
enum { BGC_FILE_METADATA, BGC_GCODE, BGC_SLICER_METADATA, BGC_PRINTER_METADATA, BGC_PRINT_METADATA, BGC_THUMBNAIL };
enum { BGC_COMPRESS_NONE, BGC_COMPRESS_DEFLATE, BGC_COMPRESS_HEATSHRINK_11_4, BGC_COMPRESS_HEATSHRINK_12_4 };
enum { BGC_ENCODE_NONE, BGC_ENCODE_MEATPACK, BGC_ENCODE_MEATPACK_COMMENTS };

#define HSD_INPUT_BUFFER_SIZE 256
#define HSD_LOOKAHEAD_BITS 4
#define HSD ((heatshrink_decoder *)hsd)

static uint16_t get_u16(const uint8_t *b) { return b[0] | (uint16_t(b[1]) << 8); }
static uint32_t get_u32(const uint8_t *b) { return get_u16(b) | (uint32_t(get_u16(b + 2)) << 16); }

// CRC-32 as used by zlib, four bits at a time to keep the table small
static uint32_t crc32_update(uint32_t crc, const uint8_t *data, size_t len) {
  static const uint32_t table[16] = {
    0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
    0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C
  };
  crc = ~crc;
  while (len--) {
    crc ^= *data++;
    crc = table[crc & 0x0F] ^ (crc >> 4);
    crc = table[crc & 0x0F] ^ (crc >> 4);
  }
  return ~crc;
}

bool BGCodeDecoder::isBGCodeName(const char *name) {
  static const char ext[] = ".bgcode";
  const size_t n = strlen(name), e = sizeof(ext) - 1;
  if (n <= e) return false;
  for (size_t i = 0; i < e; i++) {
    char c = name[n - e + i];
    if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    if (c != ext[i]) return false;
  }
  return true;
}

void BGCodeDecoder::begin(sink_t s) {
  release();
  sink = s;
  err = nullptr;
  state = FILE_HEADER;
  hdrLen = 0;
  hdrNeed = BGC_FILE_HEADER_SIZE;
  hasCrc = sawGcode = false;
  outLen = 0;
}

void BGCodeDecoder::release() {
  if (hsd) heatshrink_decoder_free(HSD);
  hsd = nullptr;
  hsdWindow = 0;
}

bool BGCodeDecoder::fail(const char *msg) {
  if (!err) err = msg;
  return false;
}

// Gather the bytes of a header. Return true when it is complete.
bool BGCodeDecoder::collect(const uint8_t *&data, size_t &len) {
  size_t n = hdrNeed - hdrLen;
  if (n > len) n = len;
  memcpy(hdr + hdrLen, data, n);
  hdrLen += n;
  data += n;
  len -= n;
  return hdrLen == hdrNeed;
}

bool BGCodeDecoder::write(const uint8_t *data, size_t len) {
  if (err) return false;

  while (len) {
    switch (state) {

      case FILE_HEADER:
        if (!collect(data, len)) break;
        if (memcmp(hdr, "GCDE", 4) != 0) return fail("Not a binary G-code file");
        if (get_u32(hdr + 4) != BGC_VERSION) return fail("Unsupported version");
        if (get_u16(hdr + 8) > BGC_CHECKSUM_CRC32) return fail("Unsupported checksum");
        hasCrc = get_u16(hdr + 8) == BGC_CHECKSUM_CRC32;
        state = BLOCK_HEADER; hdrLen = 0; hdrNeed = 8; crc = 0;
        break;

      case BLOCK_HEADER:
        if (!collect(data, len)) break;
        crc = crc32_update(crc, hdr, 8);
        type = get_u16(hdr);
        compression = get_u16(hdr + 2);
        usize = dataLeft = get_u32(hdr + 4);
        if (type > BGC_THUMBNAIL) return fail("Encrypted or unknown block");
        hdrLen = 0;
        if (compression != BGC_COMPRESS_NONE) { state = BLOCK_SIZE; hdrNeed = 4; }
        else { state = BLOCK_PARAMS; hdrNeed = type == BGC_THUMBNAIL ? 6 : 2; }
        break;

      case BLOCK_SIZE:
        if (!collect(data, len)) break;
        crc = crc32_update(crc, hdr, 4);
        dataLeft = get_u32(hdr);
        state = BLOCK_PARAMS; hdrLen = 0; hdrNeed = type == BGC_THUMBNAIL ? 6 : 2;
        break;

      case BLOCK_PARAMS:
        if (!collect(data, len)) break;
        crc = crc32_update(crc, hdr, hdrNeed);
        encoding = get_u16(hdr);
        if (!startBlock()) return false;
        state = BLOCK_DATA;
        if (dataLeft) break;
        // An empty block is finished at once
        // fall through

      case BLOCK_DATA: {
        size_t n = dataLeft < len ? dataLeft : len;
        if (n) {
          crc = crc32_update(crc, data, n);
          if (type == BGC_GCODE && !blockData(data, n)) return false;
          data += n;
          len -= n;
          dataLeft -= n;
        }
        if (dataLeft) break;
        if (!endBlock()) return false;
        hdrLen = 0;
        if (hasCrc) { state = BLOCK_CRC; hdrNeed = 4; }
        else { state = BLOCK_HEADER; hdrNeed = 8; crc = 0; }
      } break;

      case BLOCK_CRC:
        if (!collect(data, len)) break;
        if (get_u32(hdr) != crc) return fail("CRC error");
        state = BLOCK_HEADER; hdrLen = 0; hdrNeed = 8; crc = 0;
        break;
    }
  }
  return true;
}

bool BGCodeDecoder::end() {
  const bool complete = !err && state == BLOCK_HEADER && hdrLen == 0;
  release();
  if (err) return false;
  if (!complete) return fail("File is truncated");
  if (!sawGcode) return fail("No G-code");
  return true;
}

// The header and parameters of a block are in. Get ready for its data.
bool BGCodeDecoder::startBlock() {
  if (type != BGC_GCODE) return true;   // Skipped

  if (compression == BGC_COMPRESS_DEFLATE) return fail("Deflate isn't supported");
  if (compression > BGC_COMPRESS_HEATSHRINK_12_4) return fail("Unknown compression");
  if (encoding > BGC_ENCODE_MEATPACK_COMMENTS) return fail("Unknown encoding");

  sawGcode = true;
  decoded = 0;
  mpReset();

  if (compression != BGC_COMPRESS_NONE) {
    const uint8_t window = compression == BGC_COMPRESS_HEATSHRINK_11_4 ? 11 : 12;
    if (hsd && hsdWindow != window) release();
    if (!hsd) {
      hsd = heatshrink_decoder_alloc(HSD_INPUT_BUFFER_SIZE, window, HSD_LOOKAHEAD_BITS);
      if (!hsd) return fail("Out of memory");
      hsdWindow = window;
    }
    else
      heatshrink_decoder_reset(HSD);
  }
  return true;
}

// Part of a G-code block's data, as it is in the file
bool BGCodeDecoder::blockData(const uint8_t *data, size_t len) {
  if (compression == BGC_COMPRESS_NONE) return decompressed(data, len);

  while (len) {
    size_t taken = 0;
    if (heatshrink_decoder_sink(HSD, (uint8_t *)data, len, &taken) < 0) return fail("Decompression error");
    data += taken;
    len -= taken;

    HSD_poll_res res;
    do {
      uint8_t buf[128];
      size_t count = 0;
      res = heatshrink_decoder_poll(HSD, buf, sizeof(buf), &count);
      if (res < 0) return fail("Decompression error");
      if (count && !decompressed(buf, count)) return false;
    } while (res == HSDR_POLL_MORE);
  }
  return true;
}

// Decompressed bytes of a G-code block
bool BGCodeDecoder::decompressed(const uint8_t *data, size_t len) {
  decoded += len;
  if (decoded > usize) return fail("Block is longer than its size");
  if (encoding == BGC_ENCODE_NONE) {
    while (len--) if (!emit(*data++)) return false;
  }
  else {
    while (len--) if (!mpByte(*data++)) return false;
  }
  return true;
}

// All of a block's data has been seen
bool BGCodeDecoder::endBlock() {
  if (type != BGC_GCODE) return true;

  if (compression != BGC_COMPRESS_NONE) {
    // Take out whatever the decompressor is still holding
    while (heatshrink_decoder_finish(HSD) == HSDR_FINISH_MORE) {
      uint8_t buf[128];
      size_t count = 0;
      if (heatshrink_decoder_poll(HSD, buf, sizeof(buf), &count) < 0) return fail("Decompression error");
      if (!count) break;
      if (!decompressed(buf, count)) return false;
    }
  }
  if (decoded != usize) return fail("Block is shorter than its size");
  return flush();
}

//
// MeatPack: two characters per byte for the fifteen most common in G-code.
// A nibble of 15 means the character didn't fit and follows as a whole byte.
// Two 0xFF bytes introduce a command byte.
// https://github.com/scottmudge/OctoPrint-MeatPack
//

void BGCodeDecoder::mpReset() {
  mpActive = mpNoSpaces = mpCmdNext = false;
  mpFFCount = mpLiterals = mpSecond = 0;
  mpLast = 0;
  mpGLine = false;
}

bool BGCodeDecoder::mpByte(uint8_t c) {
  if (c == 0xFF) {
    if (mpFFCount) { mpCmdNext = true; mpFFCount = 0; }   // Two in a row: a command follows
    else mpFFCount = 1;
    return true;
  }

  if (mpCmdNext) {
    mpCmdNext = false;
    switch (c) {
      case 251: mpActive = true; break;       // Enable packing
      case 250: mpActive = false; break;      // Disable packing
      case 249: mpReset(); break;             // Reset all
      case 247: mpNoSpaces = true; break;     // 'E' takes the place of the space
      case 246: mpNoSpaces = false; break;
    }
    return true;
  }

  // A single 0xFF was data: both of its characters follow as whole bytes
  if (mpFFCount) {
    mpFFCount = 0;
    if (!mpUnpack(0xFF)) return false;
  }
  return mpUnpack(c);
}

bool BGCodeDecoder::mpUnpack(uint8_t c) {
  static const char table[15] = { '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', '.', ' ', '\n', 'G', 'X' };

  if (!mpActive) return mpOut(c);

  // A whole character that an earlier byte announced
  if (mpLiterals) {
    --mpLiterals;
    if (!mpOut(c)) return false;
    if (mpSecond) {
      const uint8_t s = mpSecond;
      mpSecond = 0;
      return mpOut(s);
    }
    return true;
  }

  const uint8_t lo = c & 0x0F, hi = c >> 4;
  #define MP_CHAR(N) (((N) == 11 && mpNoSpaces) ? 'E' : table[N])

  if (lo == 0x0F) {
    // The first character follows as a whole byte. The second waits for it.
    mpLiterals = 1;
    if (hi == 0x0F) mpLiterals = 2;
    else mpSecond = MP_CHAR(hi);
    return true;
  }

  const uint8_t first = MP_CHAR(lo);
  if (!mpOut(first)) return false;
  if (first == '\n') return true;             // Nothing is packed after the end of a line
  if (hi == 0x0F) { mpLiterals = 1; return true; }
  return mpOut(MP_CHAR(hi));
}

/**
 * Write one unpacked character. PrusaSlicer packs G-code with the spaces taken
 * out ("G1X10Y5E.2") and may leave empty lines where comments were. Put a space
 * before each parameter of a G command and drop empty lines, as Prusa's own
 * converter does, so the stored file is the same as its output.
 */
bool BGCodeDecoder::mpOut(uint8_t c) {
  if (c == 'G' && (mpLast == 0 || mpLast == '\n'))
    mpGLine = true;
  else if (c == '\n')
    mpGLine = false;

  if (mpGLine && c && mpLast != ' ' && strchr("XYZEFIJRPWHCA", c)) {
    if (!emit(' ')) return false;
    mpLast = ' ';
  }

  if (c == '\n' && mpLast == '\n') return true;
  mpLast = c;
  return emit(c);
}

bool BGCodeDecoder::emit(uint8_t c) {
  out[outLen++] = c;
  return outLen < sizeof(out) || flush();
}

bool BGCodeDecoder::flush() {
  if (!outLen) return true;
  const uint16_t n = outLen;
  outLen = 0;
  return sink(out, n) || fail("Output failed");
}
