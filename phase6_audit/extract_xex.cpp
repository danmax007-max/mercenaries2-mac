// extract_xex.cpp — Phase 6 audit helper: extract PE image from a retail XEX2 file.
// Replicates ReXGlue SDK (Xenia-derived) load path: AES-128-CBC decrypt -> de-block -> LZX.
// Usage: ./extract_xex <in.xex> <out_image.bin>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <vector>
#include <string>

extern "C" {
#include "aes.h"  // thirdparty/aes_128: single-block AES-128
}
#include "mspack.h"
#include "lzx.h"

static const uint8_t kRetailKey[16] = {0x20, 0xB1, 0x85, 0xA5, 0x9D, 0x28, 0xFD, 0xC3,
                                       0x40, 0x58, 0x3F, 0xBB, 0x08, 0x96, 0xBF, 0x91};

static uint32_t be32(const uint8_t* p) { return (uint32_t(p[0])<<24)|(uint32_t(p[1])<<16)|(uint32_t(p[2])<<8)|p[3]; }
static uint16_t be16(const uint8_t* p) { return (uint16_t((uint32_t(p[0])<<8)|p[1])); }

// AES-128-CBC decrypt, zero IV (same semantics as SDK xex_module.cpp aes_decrypt_buffer)
static void aes_decrypt_buffer(const uint8_t* session_key, const uint8_t* in, size_t len, uint8_t* out) {
  uint8_t roundkeys[AES_ROUND_KEY_SIZE];
  aes_key_schedule_128(session_key, roundkeys);
  uint8_t ivec[16] = {0};
  for (size_t n = 0; n + 16 <= len; n += 16) {
    uint8_t block[16];
    aes_decrypt_128(roundkeys, in + n, block);
    for (int i = 0; i < 16; i++) {
      out[n + i] = block[i] ^ ivec[i];
      ivec[i] = in[n + i];
    }
  }
}

// ---- minimal mspack memory-file shim (read from buffer, write to buffer) ----
typedef struct memfile { mspack_system sys; uint8_t* buf; off_t size; off_t pos; int writable; } memfile;

static int mf_read(mspack_file* f, void* buf, int chars) {
  memfile* m = (memfile*)f;
  off_t rem = m->size - m->pos;
  off_t n = chars < rem ? chars : rem;
  if (n < 0) n = 0;
  memcpy(buf, m->buf + m->pos, (size_t)n);
  m->pos += n;
  return (int)n;
}
static int mf_write(mspack_file* f, void* buf, int chars) {
  memfile* m = (memfile*)f;
  off_t rem = m->size - m->pos;
  off_t n = chars < rem ? chars : rem;
  if (n < 0) n = 0;
  memcpy(m->buf + m->pos, buf, (size_t)n);
  m->pos += n;
  return (int)n;
}
static void* mf_alloc(mspack_system*, size_t n) { return calloc(1, n); }
static void mf_free(void* p) { free(p); }
static void mf_copy(void* s, void* d, size_t n) { memcpy(d, s, n); }

static mspack_system* mem_sys(mspack_system* sys) {
  sys = (mspack_system*)calloc(1, sizeof(mspack_system));
  sys->read = mf_read; sys->write = mf_write; sys->alloc = mf_alloc;
  sys->free = mf_free; sys->copy = mf_copy;
  return sys;
}

int main(int argc, char** argv) {
  if (argc < 3) { fprintf(stderr, "usage: %s <in.xex> <out.bin>\n", argv[0]); return 1; }
  FILE* fp = fopen(argv[1], "rb");
  if (!fp) { perror("open input"); return 1; }
  fseek(fp, 0, SEEK_END); long fsize = ftell(fp); fseek(fp, 0, SEEK_SET);
  std::vector<uint8_t> file((size_t)fsize);
  if (fread(file.data(), 1, (size_t)fsize, fp) != (size_t)fsize) { fprintf(stderr, "read fail\n"); return 1; }
  fclose(fp);

  if (memcmp(file.data(), "XEX2", 4) != 0) { fprintf(stderr, "not XEX2\n"); return 1; }
  uint32_t header_size = be32(file.data() + 8);
  uint32_t sec_off = be32(file.data() + 0x10);
  uint32_t hdr_count = be32(file.data() + 0x14);
  uint32_t image_size = be32(file.data() + sec_off + 4);
  const uint8_t* aes_key = file.data() + sec_off + 0x150;
  printf("header_size=%#x security=%#x image_size=%#x (%u MB)\n", header_size, sec_off, image_size, image_size >> 20);

  // find FILE_FORMAT_INFO opt header (key 0x3FF)
  uint32_t ffi_off = 0;
  for (uint32_t i = 0; i < hdr_count; i++) {
    uint32_t o = 0x18 + i * 8;
    if (be32(file.data() + o) == 0x000003FF) { ffi_off = be32(file.data() + o + 4); break; }
  }
  if (!ffi_off) { fprintf(stderr, "no file format info\n"); return 1; }
  uint16_t enc = be16(file.data() + ffi_off + 4);
  uint16_t comp = be16(file.data() + ffi_off + 6);
  uint32_t window = be32(file.data() + ffi_off + 8);
  uint32_t first_bs = be32(file.data() + ffi_off + 12);
  printf("encryption=%u compression=%u window=%#x first_block=%#x\n", enc, comp, window, first_bs);
  if (enc != 1 || comp != 2) { fprintf(stderr, "unsupported enc/comp\n"); return 1; }

  // session key = AES-decrypt(aes_key) with retail key
  uint8_t session_key[16];
  aes_decrypt_buffer(kRetailKey, aes_key, 16, session_key);

  // decrypt exe region
  const uint8_t* exe = file.data() + header_size;
  size_t exe_len = (size_t)fsize - header_size;
  std::vector<uint8_t> dec(exe_len);
  aes_decrypt_buffer(session_key, exe, exe_len, dec.data());

  // de-block: each block = [u32 BE size][sha1 20][chunks: u16 BE len + payload ... u16 0]
  std::vector<uint8_t> lz;
  const uint8_t* p = dec.data();
  uint32_t cur_bs = first_bs;
  int blocks = 0;
  while (cur_bs) {
    const uint8_t* pstart = p;
    uint32_t next_bs = be32(p);
    p += 24;
    const uint8_t* pnext = pstart + cur_bs;
    while (true) {
      uint32_t chunk = (uint32_t(p[0]) << 8) | p[1];
      p += 2;
      if (!chunk) break;
      lz.insert(lz.end(), p, p + chunk);
      p += chunk;
    }
    if (p > pnext) { fprintf(stderr, "block overrun\n"); return 1; }
    p = pnext;
    cur_bs = next_bs;
    blocks++;
  }
  printf("blocks=%d compressed stream=%zu bytes\n", blocks, lz.size());

  // LZX decompress into image buffer
  std::vector<uint8_t> image(image_size, 0);
  mspack_system* sys = mem_sys(nullptr);
  memfile src = {0}, dst = {0};
  src.sys = *sys; src.buf = lz.data(); src.size = (off_t)lz.size(); src.pos = 0; src.writable = 0;
  dst.sys = *sys; dst.buf = image.data(); dst.size = (off_t)image_size; dst.pos = 0; dst.writable = 1;
  int window_bits = 0;
  for (uint32_t w = window; w >>= 1;) window_bits++;
  lzxd_stream* lzxd = lzxd_init((mspack_system*)&src.sys, (mspack_file*)&src, (mspack_file*)&dst,
                                window_bits, 0, 0x8000, (off_t)image_size, 0);
  if (!lzxd) { fprintf(stderr, "lzxd_init failed (window_bits=%d)\n", window_bits); return 1; }
  int rc = lzxd_decompress(lzxd, (off_t)image_size);
  lzxd_free(lzxd);
  printf("lzxd rc=%d\n", rc);
  if (rc) return 1;

  FILE* out = fopen(argv[2], "wb");
  fwrite(image.data(), 1, image_size, out);
  fclose(out);
  printf("wrote %s (%#x bytes)\n", argv[2], image_size);

  // PE sanity + section table
  const uint8_t* mz = image.data();
  if (mz[0] != 'M' || mz[1] != 'Z') { fprintf(stderr, "no MZ!\n"); return 1; }
  uint32_t lfanew = *(uint32_t*)(mz + 0x3C);
  const uint8_t* nt = mz + lfanew;
  if (memcmp(nt, "PE\0\0", 4)) { fprintf(stderr, "no PE!\n"); return 1; }
  uint16_t nsec = *(uint16_t*)(nt + 6);
  uint16_t optsize = *(uint16_t*)(nt + 20);
  uint32_t imagebase = *(uint32_t*)(nt + 24 + 28); // OptionalHeader32 ImageBase @ +28
  const uint8_t* sec = nt + 4 + 20 + optsize;
  printf("PE: %u sections, imagebase=%#x, lfanew=%#x\n", nsec, imagebase, lfanew);
  for (int i = 0; i < nsec; i++) {
    const uint8_t* s = sec + i * 40;
    char name[9] = {0}; memcpy(name, s, 8);
    uint32_t vsz = *(uint32_t*)(s + 8), va = *(uint32_t*)(s + 12);
    uint32_t rsz = *(uint32_t*)(s + 16), rp = *(uint32_t*)(s + 20);
    uint32_t flags = *(uint32_t*)(s + 36);
    printf("  %-8s VA=%#010x VSz=%#08x Raw=%#08x@%#08x flags=%#08x\n", name, imagebase + va, vsz, rsz, rp, flags);
  }
  return 0;
}