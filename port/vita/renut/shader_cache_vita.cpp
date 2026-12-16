// bejeweled3-vita: Renut's shader cache for the Vita build, loaded at start from the user's own data.
//
// The game's translated shaders are derived from the game's files, so they never go in the VPK (port/OPTIMIZATIONS.md,
// O4). port/tools/vita_cg.py makes ux0:data/bejeweled3/vita_shaders.pack on the PC from the user's copy: XenosRecomp's
// metadata (the ShaderCacheEntry rows, vertex inputs, literals) and each translatable shader as Cg, which plume_gxm
// compiles on the console with libshacccg (once: the GXP is kept in ux0:data/bejeweled3/gxp/). Without the pack the
// cache is empty, as in milestone 1: every lookup answers "not in the cache" and draws are skipped.
#include "shader_cache.h"

#include <psp2/kernel/clib.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {
constexpr size_t kMaxEntries = 512, kMaxInputs = 4096, kMaxLiterals = 4096;
const char *const kPackPath = "ux0:data/bejeweled3/vita_shaders.pack";

struct PackHeader {
  char magic[4];
  uint32_t version, layout, entries, inputs, literals, shaders;
};
struct __attribute__((packed)) PackShader {  // then the Cg text
  uint64_t hash;
  uint32_t stage, flags, textureMask, inputMask, bytes;
};

std::vector<uint8_t> g_pack;
struct ShaderRecord {
  uint64_t hash;
  const uint8_t *data;
  uint32_t size;
};
std::vector<ShaderRecord> g_records;  // sorted by hash
}  // namespace

ShaderCacheEntry g_shaderCacheEntries[kMaxEntries] = {};
size_t g_shaderCacheEntryCount = 0;
ShaderVertexInput g_shaderVertexInputs[kMaxInputs] = {};
ShaderLiteral g_shaderLiterals[kMaxLiterals] = {};
// A valid zstd frame of zero bytes (zstd -c < /dev/null), so a decompress of the cache succeeds with nothing in it.
const uint8_t g_compressedSpirvCache[] = {0x28, 0xb5, 0x2f, 0xfd, 0x24, 0x00, 0x01, 0x00,
                                          0x00, 0x99, 0xe9, 0xd8, 0x51};
const size_t g_spirvCacheCompressedSize = sizeof(g_compressedSpirvCache);
const size_t g_spirvCacheDecompressedSize = 0;
extern const uint32_t g_shaderCacheLayout = kShaderCacheLayout;

namespace {
bool LoadPack() {
  FILE *f = std::fopen(kPackPath, "rb");
  if (!f) {
    sceClibPrintf("[shader_cache_vita] no %s: the game's shaders are not available (draws are skipped)\n",
                 kPackPath);
    return false;
  }
  std::fseek(f, 0, SEEK_END);
  const long size = std::ftell(f);
  std::fseek(f, 0, SEEK_SET);
  g_pack.resize(size_t(size > 0 ? size : 0));
  const bool read = size > 0 && std::fread(g_pack.data(), 1, g_pack.size(), f) == g_pack.size();
  std::fclose(f);
  PackHeader h{};
  if (!read || g_pack.size() < sizeof(h)) {
    sceClibPrintf("[shader_cache_vita] %s: short read\n", kPackPath);
    return false;
  }
  std::memcpy(&h, g_pack.data(), sizeof(h));
  if (std::memcmp(h.magic, "BJ3G", 4) != 0 || h.version != 1 || h.layout != kShaderCacheLayout ||
      h.entries > kMaxEntries || h.inputs > kMaxInputs || h.literals > kMaxLiterals) {
    sceClibPrintf("[shader_cache_vita] %s: not a pack this build reads (version %u, layout %u)\n", kPackPath,
                 h.version, h.layout);
    return false;
  }
  size_t off = sizeof(h);
  static_assert(sizeof(ShaderCacheEntry) == 120, "pack rows are layout 7's 120-byte entries");
  static_assert(sizeof(ShaderVertexInput) == 8 && sizeof(ShaderLiteral) == 20, "pack row sizes");
  const size_t need = off + h.entries * sizeof(ShaderCacheEntry) + h.inputs * sizeof(ShaderVertexInput) +
                      h.literals * sizeof(ShaderLiteral);
  if (need > g_pack.size())
    return false;
  std::memcpy(g_shaderCacheEntries, g_pack.data() + off, h.entries * sizeof(ShaderCacheEntry));
  off += h.entries * sizeof(ShaderCacheEntry);
  std::memcpy(g_shaderVertexInputs, g_pack.data() + off, h.inputs * sizeof(ShaderVertexInput));
  off += h.inputs * sizeof(ShaderVertexInput);
  std::memcpy(g_shaderLiterals, g_pack.data() + off, h.literals * sizeof(ShaderLiteral));
  off += h.literals * sizeof(ShaderLiteral);
  for (uint32_t i = 0; i < h.shaders; ++i) {
    PackShader s;
    static_assert(sizeof(PackShader) == 28, "vita_cg.py's record header");
    std::memcpy(&s, g_pack.data() + off, std::min(sizeof(s), g_pack.size() - off));
    if (off + sizeof(s) > g_pack.size() || off + sizeof(s) + s.bytes > g_pack.size()) {
      sceClibPrintf("[shader_cache_vita] %s: record %u runs past the end\n", kPackPath, i);
      return false;
    }
    g_records.push_back({s.hash, g_pack.data() + off, uint32_t(sizeof(s) + s.bytes)});
    off += sizeof(s) + s.bytes;
  }
  std::sort(g_records.begin(), g_records.end(),
            [](const ShaderRecord &a, const ShaderRecord &b) { return a.hash < b.hash; });
  // Entries without a translated shader stay: Renut knows them, and their draws fail at pipeline creation (logged
  // once) as before.
  g_shaderCacheEntryCount = h.entries;
  sceClibPrintf("[shader_cache_vita] %s: %u entries, %u shaders as Cg\n", kPackPath, h.entries, h.shaders);
  return true;
}

const bool g_loaded = LoadPack();
}  // namespace

// The pack's record for a shader (PackShader + Cg), what plume_gxm's createShader takes; null when not translated.
const void *VitaShaderRecord(uint64_t hash, uint32_t *size) {
  (void)g_loaded;
  size_t lo = 0, hi = g_records.size();
  while (lo < hi) {
    const size_t mid = (lo + hi) / 2;
    if (g_records[mid].hash < hash)
      lo = mid + 1;
    else
      hi = mid;
  }
  if (lo == g_records.size() || g_records[lo].hash != hash)
    return nullptr;
  *size = g_records[lo].size;
  return g_records[lo].data;
}

// The index'th record in hash order (plume_gxm compiles them all when the device starts); null past the end.
const void *VitaShaderRecordAt(uint32_t index, uint32_t *size) {
  (void)g_loaded;
  if (index >= g_records.size())
    return nullptr;
  *size = g_records[index].size;
  return g_records[index].data;
}
