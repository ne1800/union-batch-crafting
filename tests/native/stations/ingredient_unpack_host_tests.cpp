// SPDX-License-Identifier: MIT
// Windows-x86 host for src/plugin/crafting/ingredient_unpack.cpp and context.cpp.
// Maps real local PE and DAT images into private RAM and exercises both
// prepare_ingredient_inventory and prepare_animation_inventory across all
// module combinations in Night of the Raven (DNdR) and L'Hiver.
#include <windows.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "ubc/core/crafting_result.hpp"
#include "ubc/core/crafting_session.hpp"
#include "ubc/engine/windows_module_identity.hpp"
#include "ubc/stations/alchemy/alchemy_extra_dependencies.hpp"
#include "ubc/stations/bow/bow_item_native.hpp"
#include "ubc/stations/bow/bow_item_renderer.hpp"
#include "ubc/stations/forge/forge_stock.hpp"
#include "../../../src/plugin/crafting/inventory_unpack_windows.hpp"

namespace unpack_host {
namespace rt = ubc::runtime_script;
namespace xdep = ubc::alchemy_extra_dependencies;
namespace native = ubc::bow_item_native;
namespace render = ubc::bow_item_renderer;

inline unsigned checks = 0, failures = 0;
inline void check(bool condition, const char* label, int line) {
  ++checks;
  if (!condition) {
    ++failures;
    std::fprintf(stderr, "FAIL (line %d): %s\n", line, label);
  }
}
#define CHECK(cond, msg) unpack_host::check((cond), (msg), __LINE__)

inline void die(const char* what, int line, std::uint32_t addr = 0) {
  std::fprintf(stderr, "ABORT (%s:%d addr=0x%x)\n", what, line, addr);
  std::fflush(stderr);
  std::abort();
}
#define DIE(what) unpack_host::die((what), __LINE__)
#define DIE_ADDR(what, a) unpack_host::die((what), __LINE__, (a))
inline std::uint32_t u32(const std::uint8_t* p) noexcept { return rt::detail::u32(p); }
inline void put32(std::uint8_t* p, std::uint32_t v) noexcept {
  for (unsigned i = 0; i < 4; ++i)
    p[i] = static_cast<std::uint8_t>(v >> (8u * i));
}
inline ubc::lhiver::Digest sha256(const void* data, std::size_t n) noexcept {
  ubc::Sha256 h;
  h.update(data, n);
  return h.finish();
}
inline std::vector<std::uint8_t> read_file(const char* path, std::size_t max_bytes) {
  std::ifstream in(path, std::ios::binary | std::ios::ate);
  if (!in) {
    std::fprintf(stderr, "Cannot open file: %s\n", path);
    std::abort();
  }
  const auto sz = in.tellg();
  if (sz <= 0 || static_cast<std::uint64_t>(sz) > max_bytes)
    std::abort();
  std::vector<std::uint8_t> out(static_cast<std::size_t>(sz));
  in.seekg(0);
  in.read(reinterpret_cast<char*>(out.data()), sz);
  if (!in)
    std::abort();
  return out;
}

struct Image {
  std::map<std::uint32_t, std::vector<std::uint8_t>> blocks;
  void block(std::uint32_t addr, std::size_t n) { blocks[addr].resize(n); }
  std::uint8_t* at(std::uint32_t addr, std::size_t n) {
    auto it = blocks.upper_bound(addr);
    if (it == blocks.begin())
      return nullptr;
    --it;
    const auto off = static_cast<std::size_t>(addr - it->first);
    return off <= it->second.size() && n <= it->second.size() - off ? it->second.data() + off
                                                                    : nullptr;
  }
  const std::uint8_t* at(std::uint32_t addr, std::size_t n) const {
    auto it = blocks.upper_bound(addr);
    if (it == blocks.begin())
      return nullptr;
    --it;
    const auto off = static_cast<std::size_t>(addr - it->first);
    return off <= it->second.size() && n <= it->second.size() - off ? it->second.data() + off
                                                                    : nullptr;
  }
  void ensure_put(std::uint32_t addr, std::uint32_t v) {
    auto* p = at(addr, 4);
    if (!p) {
      block(addr, 4);
      p = at(addr, 4);
    }
    put32(p, v);
  }
  void put(std::uint32_t addr, std::uint32_t v) {
    auto* p = at(addr, 4);
    if (!p)
      DIE_ADDR("Image::put", addr);
    put32(p, v);
  }
  void put_text(std::uint32_t addr, const std::string& s) {
    block(addr, s.size() + 1);
    std::memcpy(at(addr, s.size() + 1), s.c_str(), s.size() + 1);
  }
  void patch_call(std::uint32_t at_addr, std::uint32_t target) {
    auto* p = at(at_addr, 5);
    if (!p)
      DIE_ADDR("Image::patch_call", at_addr);
    p[0] = 0xe8;
    put32(p + 1, target - at_addr - 5u);
  }
  void patch_jmp(std::uint32_t at_addr, std::uint32_t target) {
    auto* p = at(at_addr, 5);
    if (!p)
      DIE_ADDR("Image::patch_jmp", at_addr);
    p[0] = 0xe9;
    put32(p + 1, target - at_addr - 5u);
  }
  bool copy_out(std::uint32_t addr, void* out, std::size_t n) const noexcept {
    if (!n)
      return true;
    const auto* p = at(addr, n);
    if (!p)
      return false;
    std::memcpy(out, p, n);
    return true;
  }
};

struct PE {
  std::vector<std::uint8_t> bytes;
  std::uint32_t base = 0, size = 0, nt = 0, sections = 0, count = 0;
  PE(const char* path, const ubc::lhiver::Digest& expected) : bytes(read_file(path, 16u << 20)) {
    if (sha256(bytes.data(), bytes.size()) != expected || bytes.size() < 256)
      std::abort();
    nt = get(60);
    if (get(nt) != 0x4550)
      std::abort();
    base = get(nt + 52);
    size = get(nt + 80);
    count = half(nt + 6);
    sections = nt + 24 + half(nt + 20);
    if (!count || count > 32 || size > (16u << 20) ||
        static_cast<std::uint64_t>(sections) + 40u * count > bytes.size())
      std::abort();
  }
  std::uint32_t get(std::size_t off) const {
    if (off > bytes.size() || bytes.size() - off < 4)
      std::abort();
    return u32(bytes.data() + off);
  }
  std::uint16_t half(std::size_t off) const {
    if (off > bytes.size() || bytes.size() - off < 2)
      std::abort();
    return static_cast<std::uint16_t>(bytes[off] | (unsigned{bytes[off + 1]} << 8u));
  }
  const std::uint8_t* at(std::uint32_t address, std::size_t n) const {
    if (address < base)
      std::abort();
    const auto rva = address - base;
    if (rva < 0x1000 && rva + n <= bytes.size())
      return bytes.data() + rva;
    for (std::uint32_t i = 0; i < count; ++i) {
      const auto p = sections + i * 40;
      const auto start = get(p + 12), length = get(p + 16), raw = get(p + 20);
      if (rva >= start && rva - start <= length && n <= length - (rva - start) &&
          static_cast<std::uint64_t>(raw) + rva - start + n <= bytes.size())
        return bytes.data() + raw + rva - start;
    }
    std::abort();
  }
  void copy(Image& img, std::uint32_t address, std::size_t n) const {
    img.block(address, n);
    std::memcpy(img.at(address, n), at(address, n), n);
  }
  void load(Image& img, std::uint32_t relocated) const {
    img.block(relocated, size);
    std::memcpy(img.at(relocated, 0x1000), bytes.data(), 0x1000);
    for (std::uint32_t i = 0; i < count; ++i) {
      const auto p = sections + i * 40;
      const auto start = get(p + 12), length = get(p + 16), raw = get(p + 20);
      if (static_cast<std::uint64_t>(raw) + length > bytes.size() ||
          static_cast<std::uint64_t>(start) + length > size)
        std::abort();
      std::memcpy(img.at(relocated + start, length), bytes.data() + raw, length);
    }
    const auto reloc = get(nt + 24 + 96 + 5 * 8), length = get(nt + 24 + 100 + 5 * 8);
    std::uint32_t pos = 0;
    while (pos < length) {
      const auto* h = at(base + reloc + pos, 8);
      const auto page = u32(h), block = u32(h + 4);
      if (block < 8 || block > length - pos)
        std::abort();
      for (std::uint32_t i = 8; i < block; i += 2) {
        const auto* e = at(base + reloc + pos + i, 2);
        const auto value = unsigned{e[0]} | (unsigned{e[1]} << 8u);
        if ((value >> 12) == 3) {
          const auto a = relocated + page + (value & 4095u);
          img.put(a, u32(img.at(a, 4)) + relocated - base);
        } else if (value >> 12)
          std::abort();
      }
      pos += block;
    }
  }
};

struct DatImage {
  std::uint32_t symbol_count = 0, code_length = 0;
  std::vector<std::uint8_t> table_bytes, symbol_bytes, pool_bytes, code_bytes;
  static constexpr std::uint32_t table_base = 0x20000000;
  static constexpr std::uint32_t symbols_base = 0x21000000;
  static constexpr std::uint32_t code_base = 0x24000000;
  static constexpr std::uint32_t pool_base = 0x28000000;

  std::uint32_t alloc_pool(std::size_t n) {
    while (pool_bytes.size() % 4u)
      pool_bytes.push_back(0);
    const auto off = static_cast<std::uint32_t>(pool_bytes.size());
    pool_bytes.resize(pool_bytes.size() + n, 0);
    return pool_base + off;
  }
  std::uint32_t store_text(const std::string& s) {
    const auto addr = alloc_pool(s.size() + 1);
    std::memcpy(pool_bytes.data() + (addr - pool_base), s.c_str(), s.size() + 1);
    return addr;
  }
  void parse(const std::vector<std::uint8_t>& data, const ubc::lhiver::Digest& expected_sha,
             std::uint32_t expected_symbols, std::uint32_t expected_code) {
    if (sha256(data.data(), data.size()) != expected_sha)
      std::abort();
    std::size_t p = 0;
    auto skip = [&](std::size_t n) {
      if (p > data.size() || n > data.size() - p)
        std::abort();
      p += n;
    };
    auto number = [&]() {
      const auto old = p;
      skip(4);
      return u32(data.data() + old);
    };
    auto line = [&]() {
      const auto old = p;
      while (p < data.size() && data[p] != 10)
        ++p;
      if (p == data.size())
        std::abort();
      const auto end = p++;
      return std::string(reinterpret_cast<const char*>(data.data() + old), end - old);
    };
    skip(1);
    symbol_count = number();
    if (symbol_count != expected_symbols)
      std::abort();
    skip(static_cast<std::size_t>(symbol_count) * 4u);
    table_bytes.assign(static_cast<std::size_t>(symbol_count) * 4u, 0);
    symbol_bytes.assign(static_cast<std::size_t>(symbol_count) * 0x3cu, 0);
    pool_bytes.reserve(8u << 20);
    for (std::uint32_t i = 0; i < symbol_count; ++i) {
      const auto sym_addr = symbols_base + i * 0x3cu;
      put32(table_bytes.data() + i * 4u, sym_addr);
      auto* s = symbol_bytes.data() + i * 0x3cu;
      put32(s, 0x82e6f0);
      const auto named = number();
      if (named > 1)
        std::abort();
      if (named) {
        const auto name = line();
        const auto ptr = store_text(name);
        put32(s + 8, ptr);
        put32(s + 12, static_cast<std::uint32_t>(name.size()));
        put32(s + 16, static_cast<std::uint32_t>(name.size() + 1));
      }
      const auto offset = number();
      const auto props = number();
      const auto elements = props & 4095u, type = (props >> 12u) & 15u,
                 flags = (props >> 16u) & 63u;
      skip(20); // 5 source position ints
      std::uint32_t data_word = 0;
      if (!(flags & 4u)) {
        if (type == 1 || type == 2) {
          if (elements == 1) {
            data_word = number();
          } else if (elements > 1) {
            const auto arr = alloc_pool(static_cast<std::size_t>(elements) * 4u);
            for (std::uint32_t k = 0; k < elements; ++k)
              put32(pool_bytes.data() + (arr - pool_base) + k * 4u, number());
            data_word = arr;
          }
        } else if (type == 3) {
          if (elements > 0) {
            const auto arr = alloc_pool(static_cast<std::size_t>(elements) * 20u);
            for (std::uint32_t k = 0; k < elements; ++k) {
              const auto text = line();
              const auto ptr = text.empty() ? 0u : store_text(text);
              auto* zs = pool_bytes.data() + (arr - pool_base) + k * 20u;
              put32(zs, 0x82e6f0);
              put32(zs + 8, ptr);
              put32(zs + 12, static_cast<std::uint32_t>(text.size()));
              put32(zs + 16, text.empty() ? 0u : static_cast<std::uint32_t>(text.size() + 1));
            }
            data_word = arr;
          }
        } else if (type >= 4 && type <= 7) {
          data_word = number();
        } else if (type > 7) {
          std::abort();
        }
      }
      const auto parent = static_cast<std::int32_t>(number());
      put32(s + 0x18, data_word);
      put32(s + 0x1c, offset);
      put32(s + 0x20, props);
      put32(s + 0x38, parent < 0 ? 0u : symbols_base + static_cast<std::uint32_t>(parent) * 0x3cu);
    }
    code_length = number();
    if (code_length != expected_code || data.size() - p != code_length)
      std::abort();
    code_bytes.assign(data.begin() + static_cast<std::ptrdiff_t>(p), data.end());
  }
  static DatImage from_vdf(const char* archive_path, const ubc::lhiver::Digest& expected_sha,
                           std::uint32_t expected_symbols, std::uint32_t expected_code) {
    std::ifstream in(archive_path, std::ios::binary | std::ios::ate);
    if (!in)
      std::abort();
    const auto sz = in.tellg();
    std::array<std::uint8_t, 296> h{};
    in.seekg(0);
    in.read(reinterpret_cast<char*>(h.data()), h.size());
    const auto count = u32(h.data() + 272), start = u32(h.data() + 288);
    if (!in || count > 20000 || u32(h.data() + 292) != 80 ||
        static_cast<std::uint64_t>(start) + count * 80u > static_cast<std::uint64_t>(sz))
      std::abort();
    std::vector<std::uint8_t> entries(count * 80u);
    in.seekg(start);
    in.read(reinterpret_cast<char*>(entries.data()), static_cast<std::streamsize>(entries.size()));
    unsigned found = 0;
    std::uint32_t offset = 0, length = 0;
    for (std::uint32_t i = 0; i < count; ++i) {
      const auto* e = entries.data() + 80u * i;
      std::size_t n = 64;
      while (n && (e[n - 1] == 0 || e[n - 1] == ' '))
        --n;
      if (n == 10 && !std::memcmp(e, "GOTHIC.DAT", 10)) {
        ++found;
        offset = u32(e + 64);
        length = u32(e + 68);
      }
    }
    if (!in || found != 1 || length > (16u << 20) ||
        static_cast<std::uint64_t>(offset) + length > static_cast<std::uint64_t>(sz))
      std::abort();
    std::vector<std::uint8_t> raw(length);
    in.seekg(offset);
    in.read(reinterpret_cast<char*>(raw.data()), length);
    if (!in)
      std::abort();
    DatImage out;
    out.parse(raw, expected_sha, expected_symbols, expected_code);
    return out;
  }
  static DatImage from_file(const char* dat_path, const ubc::lhiver::Digest& expected_sha,
                            std::uint32_t expected_symbols, std::uint32_t expected_code) {
    const auto raw = read_file(dat_path, 16u << 20);
    DatImage out;
    out.parse(raw, expected_sha, expected_symbols, expected_code);
    return out;
  }
  void map_into(Image& img) const {
    img.blocks[table_base] = table_bytes;
    img.blocks[symbols_base] = symbol_bytes;
    img.blocks[code_base] = code_bytes;
    img.blocks[pool_base] = pool_bytes;
    // Note: game_parser (0xAB40C0) and information_manager (0xAAC458) are inside
    // the contiguous Gothic2.exe block (0x400000..0xB52000), so use image.put directly.
    img.put(ubc::lhiver::game_parser + 0x18, table_base);
    img.put(ubc::lhiver::game_parser + 0x1c, symbol_count);
    img.put(ubc::lhiver::game_parser + 0x20, symbol_count);
    img.put(ubc::lhiver::game_parser + 0x48, code_base);
    img.put(ubc::lhiver::game_parser + 0x4c, code_base);
    img.put(ubc::lhiver::game_parser + 0x50, code_base + code_length);
    img.put(ubc::lhiver::game_parser + 0x54, code_length);
  }
  static std::uint32_t symbol_addr(std::uint32_t id) noexcept { return symbols_base + id * 0x3cu; }
};

struct MockModuleEntry {
  const wchar_t* name;
  bool loaded = false;
  std::uint32_t base = 0, size = 0;
  ubc::lhiver::Digest digest{};
};

struct UnpackCall {
  std::uint32_t function = 0, inventory = 0, name_symbol = 0;
  std::string item_name;
};

struct EventRecord {
  std::string name;
  int detail = 0, quantity = 0;
  std::string fields;
};

enum class BalanceFault { none, short_merge, corrupt_other, leftover_token };

struct HostState {
  Image* image = nullptr;
  std::uint32_t loader_epoch = 1;
  std::array<MockModuleEntry, 7> modules{{
      {L"ZBUGFIXES.DLL"},
      {L"shw32.dll"},
      {L"zParserExtender.dll"},
      {L"msvcr100.dll"},
      {L"g2a_avx2.dll"},
      {L"UNION_VOB_LOCATOR.DLL"},
      {L"FOREIGN_PLUGIN.DLL"},
  }};
  std::uint32_t hero = 0x01008000;
  std::uint32_t next_pack_addr = 0x01600000;
  BalanceFault balance_fault = BalanceFault::none;
  void (*on_copy)(std::uint32_t addr, std::size_t size) = nullptr;
  std::vector<UnpackCall> calls;
  std::vector<EventRecord> events;
  ubc::CraftingSnapshot snapshot{};
  ubc::StationRecipeHands hands{};

  MockModuleEntry* find_module(const wchar_t* name) noexcept {
    if (!name)
      return nullptr;
    for (auto& m : modules)
      if (_wcsicmp(m.name, name) == 0)
        return &m;
    return nullptr;
  }
  void reset_modules() {
    ++loader_epoch;
    for (auto& m : modules) {
      m.loaded = false;
      m.base = 0;
      m.size = 0;
      m.digest = {};
    }
  }
  void load_module(const wchar_t* name, std::uint32_t base, std::uint32_t size,
                   const ubc::lhiver::Digest& digest) {
    auto* m = find_module(name);
    if (!m)
      std::abort();
    m->loaded = true;
    m->base = base;
    m->size = size;
    m->digest = digest;
  }
  bool executable_image_target(std::uint32_t target) const noexcept {
    if (target >= 0x401000u && target < 0xb52000u)
      return true;
    for (const auto& m : modules)
      if (m.loaded && m.size > 0x1000u && target >= m.base + 0x1000u && target - m.base < m.size)
        return true;
    return false;
  }
  std::uint32_t simulate_create_from_pack(std::uint32_t fn, std::uint32_t inv,
                                          std::uint32_t name_sym) {
    if (!image)
      return 0;
    // Read zSTRING at name_sym (+0x08 ptr, +0x0c len)
    std::uint32_t str_ptr = 0, str_len = 0;
    if (!image->copy_out(name_sym + 8, &str_ptr, 4) ||
        !image->copy_out(name_sym + 12, &str_len, 4) || !str_len || str_len > 128)
      return 0;
    std::string item_name(str_len, '\0');
    if (!image->copy_out(str_ptr, item_name.data(), str_len))
      return 0;
    calls.push_back({fn, inv, name_sym, item_name});
    if (fn != 0x70f860 || inv != hero + 0x668)
      return 0;

    // Parse current packString at hero + 0x724 / 0x728
    std::uint32_t pack_ptr = 0, pack_len = 0;
    if (!image->copy_out(hero + 0x724, &pack_ptr, 4) ||
        !image->copy_out(hero + 0x728, &pack_len, 4))
      return 0;
    std::string pack_str(pack_len, '\0');
    if (pack_len && !image->copy_out(pack_ptr, pack_str.data(), pack_len))
      return 0;

    // Find exact token "<ITEM_NAME>:<AMOUNT>" bounded by start/comma and comma/end
    const std::string prefix = item_name + ":";
    std::size_t pos = 0;
    std::size_t found_start = std::string::npos, found_end = std::string::npos;
    std::uint32_t packed_amount = 0;
    while (pos < pack_str.size()) {
      const auto comma = pack_str.find(',', pos);
      const auto end = comma == std::string::npos ? pack_str.size() : comma;
      if (end - pos > prefix.size() && pack_str.compare(pos, prefix.size(), prefix) == 0) {
        const auto digits = pack_str.substr(pos + prefix.size(), end - pos - prefix.size());
        packed_amount = static_cast<std::uint32_t>(std::strtoul(digits.c_str(), nullptr, 10));
        found_start = pos;
        found_end = end;
        break;
      }
      if (comma == std::string::npos)
        break;
      pos = comma + 1;
    }
    if (found_start == std::string::npos || !packed_amount)
      return 0;

    // Remove token cleanly and relocate packString (simulating zSTRING reallocation).
    if (balance_fault != BalanceFault::leftover_token) {
      std::string next_pack;
      if (found_end < pack_str.size()) {
        next_pack = pack_str.substr(0, found_start) + pack_str.substr(found_end + 1);
      } else if (found_start > 0) {
        next_pack = pack_str.substr(0, found_start - 1);
      }
      const auto new_addr = next_pack_addr;
      next_pack_addr += 0x1000;
      image->put_text(new_addr, next_pack);
      image->put(hero + 0x724, next_pack.empty() ? 0u : new_addr);
      image->put(hero + 0x728, static_cast<std::uint32_t>(next_pack.size()));
      image->put(hero + 0x72c, static_cast<std::uint32_t>(next_pack.size()));
    }

    // Find matching listed oCItem by symbol name and merge amount.
    std::uint32_t node = 0;
    if (!image->copy_out(hero + 0x718, &node, 4))
      return 0;
    std::uint32_t merged_obj = 0;
    while (node) {
      std::uint32_t obj = 0, next_node = 0, sym_id = 0, amt = 0;
      if (!image->copy_out(node + 4, &obj, 4) || !image->copy_out(node + 8, &next_node, 4) ||
          !image->copy_out(obj + 0x330, &sym_id, 4) || !image->copy_out(obj + 0x32c, &amt, 4))
        return 0;
      const auto sym_obj = DatImage::symbol_addr(sym_id);
      std::uint32_t sp = 0, sl = 0;
      if (image->copy_out(sym_obj + 8, &sp, 4) && image->copy_out(sym_obj + 12, &sl, 4) &&
          sl == item_name.size()) {
        std::string cand(sl, '\0');
        if (image->copy_out(sp, cand.data(), sl) && cand == item_name) {
          const auto delta =
              balance_fault == BalanceFault::short_merge ? packed_amount - 1u : packed_amount;
          image->put(obj + 0x32c, amt + delta);
          merged_obj = obj;
        }
      } else if (balance_fault == BalanceFault::corrupt_other && merged_obj) {
        image->put(obj + 0x32c, amt + 1u);
      }
      node = next_node;
    }
    return merged_obj;
  }
};

inline HostState host;

inline HMODULE WINAPI get_module_handle_w(LPCWSTR name) noexcept {
  if (auto* m = host.find_module(name))
    return m->loaded ? reinterpret_cast<HMODULE>(static_cast<std::uintptr_t>(m->base)) : nullptr;
  return ::GetModuleHandleW(name);
}
} // namespace unpack_host

namespace ubc::unpack_host_windows {
using namespace windows_probe;

inline bool copy_memory(void*, std::uint32_t address, void* out, std::size_t size) noexcept {
  if (unpack_host::host.on_copy)
    unpack_host::host.on_copy(address, size);
  return unpack_host::host.image && unpack_host::host.image->copy_out(address, out, size);
}
inline bool readable(const void* address, std::size_t size, bool = false, bool = false) noexcept {
  return unpack_host::host.image &&
         unpack_host::host.image->at(
             static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(address)), size) !=
             nullptr;
}

class LoadedModuleIdentity {
public:
  bool acquire(const wchar_t* name, std::uint32_t expected_size,
               const lhiver::Digest& expected_digest, bool retain_untested = false) noexcept {
    sync_epoch();
    if (attempted_)
      return false;
    auto* entry = unpack_host::host.find_module(name);
    if (!entry || !entry->loaded)
      return false;
    attempted_ = true;
    base_ = entry->base;
    image_size_ = entry->size;
    digest_ = entry->digest;
    tested_ = (digest_ == expected_digest && image_size_ == expected_size);
    valid_ = tested_ || retain_untested;
    return valid_;
  }
  bool current() const noexcept {
    sync_epoch();
    return tested_ && valid_;
  }
  bool observed() const noexcept {
    sync_epoch();
    return valid_;
  }
  bool mark_untested_logged() noexcept {
    sync_epoch();
    if (!valid_ || tested_ || untested_logged_)
      return false;
    untested_logged_ = true;
    return true;
  }
  static bool executable_page(std::uint32_t base, std::uint32_t target) noexcept {
    return target >= base + 0x1000;
  }
  static bool executable_image_target(std::uint32_t target) noexcept {
    return unpack_host::host.executable_image_target(target);
  }
  std::uint32_t base() const noexcept {
    sync_epoch();
    return valid_ ? base_ : 0;
  }
  std::uint32_t image_size() const noexcept {
    sync_epoch();
    return valid_ ? image_size_ : 0;
  }
  lhiver::Digest digest() const noexcept {
    sync_epoch();
    return valid_ ? digest_ : lhiver::Digest{};
  }

private:
  void sync_epoch() const noexcept {
    if (epoch_ != unpack_host::host.loader_epoch) {
      epoch_ = unpack_host::host.loader_epoch;
      attempted_ = valid_ = tested_ = untested_logged_ = false;
      base_ = image_size_ = 0;
      digest_ = {};
    }
  }
  mutable std::uint32_t epoch_ = 0;
  mutable bool attempted_ = false, valid_ = false, tested_ = false, untested_logged_ = false;
  mutable std::uint32_t base_ = 0, image_size_ = 0;
  mutable lhiver::Digest digest_{};
};
} // namespace ubc::unpack_host_windows

namespace ubc_native::unpack_host_inventory_unpack {
using CreateFromPack = inventory_unpack::CreateFromPack;
using UnpackCategory = inventory_unpack::UnpackCategory;
inline void interrupted() noexcept {}
inline std::uint32_t create(CreateFromPack call, void* inventory, const void* name) {
  return unpack_host::host.simulate_create_from_pack(
      static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(call)),
      static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(inventory)),
      static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(name)));
}
inline bool category(UnpackCategory call, void* inventory) {
  return inventory_unpack::category(call, inventory);
}
} // namespace ubc_native::unpack_host_inventory_unpack

#define windows_probe unpack_host_windows
#define inventory_unpack unpack_host_inventory_unpack
#define GetModuleHandleW unpack_host::get_module_handle_w
#include "../../../src/plugin/crafting/state.cpp"
#include "../../../src/plugin/crafting/context.cpp"
#include "../../../src/plugin/crafting/ingredient_unpack.cpp"
#undef GetModuleHandleW
#undef inventory_unpack
#undef windows_probe

namespace ubc::native_crafting_ammo {
bool healthy() noexcept { return true; }
} // namespace ubc::native_crafting_ammo

namespace ubc_native {
bool execution_enabled = true;
GrindPreviewScope grind_preview_scope{};
bool grind_frame_capture_quiet() noexcept { return true; }
scat::Station station_kind(cat::Station kind) noexcept {
  return kind == cat::Station::leather ? scat::Station::leatherwork
         : kind == cat::Station::saw   ? scat::Station::saw
                                       : scat::Station::forge;
}
void event(const char* name, int detail, int quantity, const char* fields) noexcept {
  unpack_host::host.events.push_back({name ? name : "", detail, quantity, fields ? fields : ""});
}
void __fastcall observe_end(void*, void*, void*, int) {}
Capture capture(const Context&, const GrindPreviewLease*, ubc::BowMenuTrace*,
                const PreparedAlchemyRows*) noexcept {
  return {unpack_host::host.snapshot, unpack_host::host.hands, 0};
}
} // namespace ubc_native

namespace unpack_host {
struct Files {
  PE exe, zbug, core, crt, zpe, renderer;
  DatImage lhiver_dat, dndr_dat;
  Files(const char* exe_p, const char* lhiver_mod_p, const char* zbug_p, const char* core_p,
        const char* crt_p, const char* zpe_p, const char* renderer_p, const char* dndr_dat_p)
      : exe(exe_p, ubc::station_abi::executable_sha256),
        zbug(zbug_p, ubc::zbug_end_compat::zbug_file_sha256),
        core(core_p, ubc::zbug_end_compat::union_file_sha256), crt(crt_p, xdep::crt_sha256),
        zpe(zpe_p, xdep::parser_extender_sha256), renderer(renderer_p, render::file_sha256),
        lhiver_dat(DatImage::from_vdf(lhiver_mod_p, ubc::lhiver::dat_sha256,
                                      ubc::lhiver::symbol_count, ubc::lhiver::code_length)),
        dndr_dat(DatImage::from_file(dndr_dat_p, ubc::dndr::dat_digest,
                                     ubc::dndr::layout_profile.symbol_count,
                                     ubc::dndr::layout_profile.code_length)) {}
};

enum class ModState { absent, verified, unknown_hash, unknown_size };
struct ModuleConfig {
  ModState zbug = ModState::absent;
  ModState zpe = ModState::absent;
  ModState renderer = ModState::verified;
  bool patch_zbug = false;
  bool patch_zpe = false;
  ModState core = ModState::verified;
  ModState crt = ModState::verified;
};

inline std::string hex_digest(const ubc::lhiver::Digest& d) {
  constexpr char digits[] = "0123456789abcdef";
  std::string out(64, '0');
  for (std::size_t i = 0; i < d.size(); ++i) {
    out[2 * i] = digits[d[i] >> 4];
    out[2 * i + 1] = digits[d[i] & 15];
  }
  return out;
}

inline void resize_pe_image(Image& img, std::uint32_t base, std::uint32_t new_size) {
  auto it = img.blocks.find(base);
  if (it == img.blocks.end())
    DIE_ADDR("resize_pe_image", base);
  if (it->second.size() < new_size)
    it->second.resize(new_size, 0);
  const auto nt = u32(img.at(base + 60, 4));
  img.put(base + nt + 80, new_size);
}

struct WorldFixture {
  static constexpr std::uint32_t game = 0x01000000, world = 0x01001000, hero = 0x01008000,
                                 mob = 0x0100a000, factory = 0x0100b000, slots_arr = 0x01030000,
                                 left_slot = 0x01031000, right_slot = 0x01031100,
                                 extra_slot = 0x01031200, mob_pos_node = 0x01040000,
                                 mob_pos = 0x01040100, dialog_view = 0x01050000;
  static constexpr std::uint32_t zbug_base = 0x68000000, core_base = 0x69000000,
                                 zpe_base = 0x6a000000, crt_base = 0x6b000000,
                                 renderer_base = 0x6c000000, foreign_base = 0x6e000000,
                                 zpe_record = 0x63000000, renderer_state = 0x64000000,
                                 renderer_device = 0x64100000, trampoline0 = 0x64200000,
                                 trampoline1 = 0x64201000;
  Image image;
  bool dndr = true;

  static std::uint32_t node_addr(std::size_t i) noexcept {
    return 0x01100000u + static_cast<std::uint32_t>(i) * 16u;
  }
  static std::uint32_t item_addr(std::size_t i) noexcept {
    return 0x01200000u + static_cast<std::uint32_t>(i) * 0x400u;
  }

  WorldFixture(const Files& files, bool is_dndr, const ModuleConfig& cfg, bool dialog_station,
               ubc::crafting_catalog::Station station_kind)
      : dndr(is_dndr) {
    // 1. Map the complete Gothic2.exe image as one contiguous block.
    files.exe.load(image, 0x400000);

    // 2. Map DAT symbols + code + parser header.
    (is_dndr ? files.dndr_dat : files.lhiver_dat).map_into(image);
    image.put(ubc::alchemy_flask_runtime::current_parser_pointer, ubc::lhiver::game_parser);

    // 3. Map shw32.dll + msvcr100.dll (always present in Union).
    files.core.load(image, core_base);
    files.crt.load(image, crt_base);
    image.ensure_put(0x82e30c, core_base + 0x35450);
    image.put(core_base + 0x812e8, crt_base + 0x10233);
    const std::array<std::uint8_t, 6> thunk{{0x55, 0x8b, 0xec, 0x5d, 0xff, 0x25}};
    std::memcpy(image.at(core_base + 0x35450, 10), thunk.data(), 6);
    image.put(core_base + 0x35456, core_base + 0x812e8);
    const std::array<std::uint8_t, 4> version_fn{{0x8b, 0x41, 0x08, 0xc3}};
    std::memcpy(image.at(core_base + 0x2d670, 4), version_fn.data(), 4);
    image.put(core_base + 0x3e96c8 + 8, 4);
    const auto pe = u32(image.at(core_base + 60, 4)), exp = u32(image.at(core_base + pe + 120, 4)),
               ord_base = u32(image.at(core_base + exp + 16, 4)),
               exp_table = u32(image.at(core_base + exp + 28, 4));
    image.put(core_base + exp_table + (258 - ord_base) * 4, 0x35450);

    // 4. Configure MockLoader and optional DLLs.
    host.reset_modules();
    {
      auto core_digest = ubc::zbug_end_compat::union_file_sha256;
      auto core_size = ubc::zbug_end_compat::union_image_size;
      if (cfg.core == ModState::unknown_hash)
        core_digest[0] ^= 0xff;
      if (cfg.core == ModState::unknown_size) {
        core_size += 0x1000;
        resize_pe_image(image, core_base, core_size);
      }
      if (cfg.core != ModState::absent)
        host.load_module(L"shw32.dll", core_base, core_size, core_digest);
    }
    {
      auto crt_digest = xdep::crt_sha256;
      std::uint32_t crt_size = 0xbe000;
      if (cfg.crt == ModState::unknown_hash)
        crt_digest[0] ^= 0xff;
      if (cfg.crt == ModState::unknown_size) {
        crt_size += 0x1000;
        resize_pe_image(image, crt_base, crt_size);
      }
      if (cfg.crt != ModState::absent)
        host.load_module(L"msvcr100.dll", crt_base, crt_size, crt_digest);
    }

    if (cfg.zbug != ModState::absent) {
      files.zbug.load(image, zbug_base);
      auto digest = ubc::zbug_end_compat::zbug_file_sha256;
      auto size = ubc::zbug_end_compat::zbug_image_size;
      if (cfg.zbug == ModState::unknown_hash)
        digest[0] ^= 0xff;
      if (cfg.zbug == ModState::unknown_size) {
        size += 0x1000;
        resize_pe_image(image, zbug_base, size);
      }
      host.load_module(L"ZBUGFIXES.DLL", zbug_base, size, digest);
      image.put(zbug_base + 0x45130, core_base + 0x3e96c8);
      image.put(zbug_base + 0x45164, core_base + 0x2d670);
      image.put(zbug_base + 0x45174, core_base + 0x35460);
      image.put(zbug_base + 0x451a8, core_base + 0x35450);
      image.put(zbug_base + 0x59840, ubc::lhiver::game_parser);
      image.put(zbug_base + 0x59014, 0xa17439b5);
    }
    if (cfg.patch_zbug) {
      const std::uint32_t rva =
          (cfg.zbug == ModState::unknown_hash || cfg.zbug == ModState::unknown_size)
              ? 0x12340u
              : ubc::grind_zbug_unpack::wrapper_rva;
      image.patch_call(0x70f860 + 0x2c, zbug_base + rva);
      image.patch_call(0x70d080 + 0x66, zbug_base + rva);
    }

    if (cfg.zpe != ModState::absent) {
      files.zpe.load(image, zpe_base);
      auto digest = xdep::parser_extender_sha256;
      auto size = xdep::parser_extender_size;
      if (cfg.zpe == ModState::unknown_hash)
        digest[0] ^= 0xff;
      if (cfg.zpe == ModState::unknown_size) {
        size += 0x1000;
        resize_pe_image(image, zpe_base, size);
      }
      host.load_module(L"zParserExtender.dll", zpe_base, size, digest);
      image.put(zpe_base + 0xc0b1c, ubc::lhiver::game_parser);
      image.put(zpe_base + 0xc44c0, zpe_record);
      image.put(zpe_base + 0xa91fc, core_base + 0x31aa0);
      image.put(zpe_base + 0xa9230, core_base + 0x2d670);
      image.put(zpe_base + 0xa92e4, core_base + 0x3e96c8);
      image.block(zpe_record, 24);
      image.put(zpe_record, core_base + 0x81df8);
      image.put(zpe_record + 12, 0);
      image.put(zpe_record + 20, 0x711bd0);
    }
    if (cfg.patch_zpe) {
      const bool unknown_zpe =
          cfg.zpe == ModState::unknown_hash || cfg.zpe == ModState::unknown_size;
      image.patch_call(0x76fde0 + 159, zpe_base + (unknown_zpe ? 0x7abc0u : 0x7d560u));
      image.patch_call(0x7926fc, zpe_base + (unknown_zpe ? 0x7def0u : 0x71c70u));
    }

    if (cfg.renderer != ModState::absent) {
      files.renderer.load(image, renderer_base);
      auto digest = render::file_sha256;
      auto size = render::image_size;
      if (cfg.renderer == ModState::unknown_hash)
        digest[0] ^= 0xff;
      if (cfg.renderer == ModState::unknown_size) {
        size += 0x1000;
        resize_pe_image(image, renderer_base, size);
      }
      host.load_module(L"g2a_avx2.dll", renderer_base, size, digest);
      image.block(renderer_state, 0x594);
      image.block(renderer_device, 0x208);
      image.put(renderer_base + 0xea6ac, renderer_state);
      image.put(renderer_base + 0xea6a0, renderer_device);
      image.put(renderer_device, renderer_base + 0xcc7dc);
      image.put(renderer_base + 0xcc7dc + 0xbc, renderer_base + 0x35e40);
      // Install both renderer hooks + trampolines.
      image.block(trampoline0, 12);
      image.block(trampoline1, 11);
      std::memcpy(image.at(trampoline0, 7), image.at(0x7800c0, 7), 7);
      image.patch_jmp(trampoline0 + 7, 0x7800c0 + 7);
      std::memcpy(image.at(trampoline1, 6), image.at(0x780990, 6), 6);
      image.patch_jmp(trampoline1 + 6, 0x780990 + 6);
      image.put(renderer_base + 0xe2a3c, trampoline0);
      image.put(renderer_base + 0xe2a40, trampoline1);
      const bool unknown_render =
          cfg.renderer == ModState::unknown_hash || cfg.renderer == ModState::unknown_size;
      image.patch_jmp(0x7800c0, renderer_base + (unknown_render ? 0x7f100u : 0x7ec00u));
      image.patch_jmp(0x780990, renderer_base + (unknown_render ? 0x7f110u : 0x7ec10u));
    }

    // 5. Set up core Gothic objects (game, world, hero, mob, factory, ClassDef chain).
    for (auto a : {game, world, hero, mob, factory, dialog_view})
      image.block(a, 0x1000);
    image.ensure_put(ubc::selection_abi::game_pointer, game);
    image.put(game, 0x83c28c);
    image.put(game + 8, world);
    image.put(game + 0x28, 0);
    image.put(world, 0x83e174);
    image.ensure_put(ubc::station_abi::hero_pointer, hero);
    image.put(hero + 0x668, ubc::mixed_hotsteel::inventory_vtable);
    image.put(hero + 0x708, hero);
    image.put(hero + 0x70c, 1);
    image.put(hero + 0x964, dialog_station ? mob : 0u);
    image.put(hero + 0x968, 0);
    image.ensure_put(0x8d8df0, factory);
    image.put(factory, 0x82f104);
    image.ensure_put(0xab1168 + 0x3c, 0xab3510);
    image.ensure_put(0xab3510 + 0x3c, 0x9a34d8);
    image.ensure_put(0x9a34d8 + 0x3c, 0x8d8cd8);
    image.ensure_put(0x8d8cd8 + 0x3c, 0);

    // Hand slots
    image.block(slots_arr, 12);
    image.block(left_slot, 0x38);
    image.block(right_slot, 0x38);
    image.block(extra_slot, 0x38);
    image.put(hero + 0x9b0, slots_arr);
    image.put(hero + 0x9b4, 3);
    image.put(hero + 0x9b8, 3);
    image.put(slots_arr, left_slot);
    image.put(slots_arr + 4, right_slot);
    image.put(slots_arr + 8, extra_slot);
    put_zstring(left_slot, 0x01032000, "ZS_LEFTHAND");
    put_zstring(right_slot, 0x01032100, "ZS_RIGHTHAND");
    put_zstring(extra_slot, 0x01032200, "ZS_SWORD");

    // Bind parser HERO & PRODUCTION_CONTEXT symbols + dialog manager when in dialog station.
    const auto hero_sym = is_dndr ? ubc::dndr::hero : ubc::lhiver::hero_symbol;
    const auto prod_sym = is_dndr ? ubc::dndr::production : ubc::lhiver::production_symbol;
    image.put(DatImage::symbol_addr(hero_sym) + 0x1c, hero);
    if (dialog_station) {
      const bool at_anvil = station_kind == ubc::crafting_catalog::Station::anvil;
      image.put(DatImage::symbol_addr(prod_sym) + 0x18, at_anvil ? 1u : 4u);
      image.put(mob + 0x1f4, 1);
      image.put(mob + 0x1f8, 1);
      image.put(mob + 0x1fc, 1);
      image.put(mob + 0x200, 0);
      image.block(mob_pos_node, 8);
      image.block(mob_pos, 0x48);
      image.put(mob + 0x18c, mob_pos_node);
      image.put(mob_pos_node, mob_pos);
      image.put(mob_pos + 0x44, hero);
      if (at_anvil) {
        put_zstring(mob + 0x1e0, 0x01041000, "SMITHWEAPON");
        put_zstring(mob + 0x1b8, 0x01041100, "BSANVIL");
        put_zstring(mob + 0x1a4, 0x01041200, is_dndr ? "ITMISWORDRAWHOT" : "");
        put_zstring(mob + 0x1cc, 0x01041300, is_dndr ? "" : "B_USEANVIL");
      } else {
        put_zstring(mob + 0x1e0, 0x01041000, "POTIONALCHEMY");
        put_zstring(mob + 0x1b8, 0x01041100, "LAB");
        put_zstring(mob + 0x1a4, 0x01041200, "ITMI_FLASK");
        put_zstring(mob + 0x1cc, 0x01041300, "");
      }
      // Information manager dialog active for hero (inside Gothic2.exe image block).
      std::memset(image.at(ubc::station_abi::information_manager, 0x60), 0, 0x60);
      image.put(ubc::station_abi::information_manager + 0x1c, dialog_view);
      image.put(ubc::station_abi::information_manager + 0x20, hero);
      image.put(ubc::station_abi::information_manager + 0x24, hero);
      image.put(ubc::station_abi::information_manager + 0x40, 1);
      image.put(ubc::station_abi::information_manager + 0x54, 1); // mode = 1
      image.put(dialog_view + 0x00, ubc::selection_abi::view_vtable);
      image.put(dialog_view + 0x24, 0x83bc10);
      image.put(dialog_view + ubc::selection_abi::view_callback,
                ubc::selection_abi::view_callback_vtable);
      image.put(dialog_view + ubc::selection_abi::view_opened, 1);
      image.put(dialog_view + ubc::selection_abi::view_active, 1);
      image.put(dialog_view + ubc::selection_abi::view_selected, 0xffffffffu);
      image.put(dialog_view + ubc::selection_abi::view_count, 0);
    }
  }

  void put_zstring(std::uint32_t at, std::uint32_t buf, const char* s) {
    const auto len = std::strlen(s);
    image.put(at, 0x82e6f0);
    image.put(at + 8, len ? buf : 0u);
    image.put(at + 12, static_cast<std::uint32_t>(len));
    image.put(at + 16, len ? static_cast<std::uint32_t>(len + 1) : 0u);
    if (len)
      image.put_text(buf, s);
  }

  struct ListedItem {
    std::int32_t symbol;
    std::uint32_t amount;
    std::uint32_t category;
    std::uint32_t flags;
  };
  void set_inventory(const std::vector<ListedItem>& listed, const std::string& packed) {
    image.put(hero + 0x718, listed.empty() ? 0u : node_addr(0));
    image.put(hero + 0x71c, 0x82e6f0);
    const std::uint32_t pack_buf = 0x01500000;
    image.put_text(pack_buf, packed);
    image.put(hero + 0x724, packed.empty() ? 0u : pack_buf);
    image.put(hero + 0x728, static_cast<std::uint32_t>(packed.size()));
    image.put(hero + 0x72c, static_cast<std::uint32_t>(packed.size()));
    for (std::size_t i = 0; i < listed.size(); ++i) {
      image.block(node_addr(i), 12);
      image.put(node_addr(i) + 4, item_addr(i));
      image.put(node_addr(i) + 8, i + 1 < listed.size() ? node_addr(i + 1) : 0u);
      image.block(item_addr(i), 0x340);
      image.put(item_addr(i), ubc::hand_detail::item_vtable);
      image.put(item_addr(i) + 4, 1);
      image.put(item_addr(i) + 0x154, listed[i].category);
      image.put(item_addr(i) + 0x158, listed[i].flags);
      image.put(item_addr(i) + 0x32c, listed[i].amount);
      image.put(item_addr(i) + 0x330, static_cast<std::uint32_t>(listed[i].symbol));
    }
  }
  void equip_extra_item(std::uint32_t item_obj, std::int32_t symbol) {
    image.block(item_obj, 0x340);
    image.put(item_obj, ubc::hand_detail::item_vtable);
    image.put(item_obj + 4, 1);
    image.put(item_obj + 0x154, 2);
    image.put(item_obj + 0x158, ubc::mixed_hotsteel::item_active);
    image.put(item_obj + 0x32c, 1);
    image.put(item_obj + 0x330, static_cast<std::uint32_t>(symbol));
    image.put(extra_slot + 0x30, item_obj);
  }
  void set_hand_item(std::uint32_t item_obj, std::int32_t symbol, bool right_hand) {
    image.block(item_obj, 0x340);
    image.put(item_obj, ubc::hand_detail::item_vtable);
    image.put(item_obj + 4, 1);
    image.put(item_obj + 0x154, 1);
    image.put(item_obj + 0x158, ubc::mixed_hotsteel::item_multi);
    image.put(item_obj + 0x32c, 1);
    image.put(item_obj + 0x330, static_cast<std::uint32_t>(symbol));
    image.put(hero + 0x968, item_obj);
    image.put((right_hand ? right_slot : left_slot) + 0x30, item_obj);
  }
  std::uint32_t listed_amount(std::size_t index) const {
    std::uint32_t amt = 0;
    if (!image.copy_out(item_addr(index) + 0x32c, &amt, 4))
      return 0;
    return amt;
  }
  std::string current_pack() const {
    std::uint32_t ptr = 0, len = 0;
    if (!image.copy_out(hero + 0x724, &ptr, 4) || !image.copy_out(hero + 0x728, &len, 4) || !len)
      return {};
    std::string s(len, '\0');
    if (!image.copy_out(ptr, s.data(), len))
      return {};
    return s;
  }
  void activate() {
    host.image = &image;
    host.hero = hero;
    host.next_pack_addr = 0x01600000;
    host.balance_fault = BalanceFault::none;
    host.on_copy = nullptr;
    host.calls.clear();
    host.events.clear();
    ubc_native::dndr_active = dndr;
    ubc_native::execution_enabled = true;
    ubc_native::disabled = false;
    ubc_native::frame = 100;
    ubc_native::generation = 1;
    ubc_native::end_compatibility_attempted = false;
    ubc_native::grind_capture_leased = false;
    ubc_native::grind_preview_scope = {};
    ubc_native::result_guard = {};
    ubc_native::reset_ingredient_inventory();
    ubc_native::initialize_end_compatibility();
  }
};

bool has_event(const char* name, int detail = -1) {
  for (const auto& ev : host.events)
    if (ev.name == name && (detail < 0 || ev.detail == detail))
      return true;
  return false;
}

unsigned count_events(const char* name, const char* needle = nullptr) {
  unsigned n = 0;
  for (const auto& ev : host.events)
    if (ev.name == name && (!needle || ev.fields.find(needle) != std::string::npos))
      ++n;
  return n;
}

bool has_untested_event(const char* module_name, std::uint32_t size,
                        const ubc::lhiver::Digest& digest) {
  const std::string expected = std::string(",\"module\":\"") + module_name +
                               "\",\"size\":" + std::to_string(size) + ",\"sha256\":\"" +
                               hex_digest(digest) + "\",\"status\":\"untested\"";
  return count_events("module_untested", expected.c_str()) == 1;
}

ubc::CraftingSnapshot make_snapshot(const ubc_native::Context& c,
                                    ubc::crafting_catalog::RecipeId id,
                                    const ubc::StationRecipeHands& hands) {
  ubc::CraftingSnapshot s{};
  s.key = ubc_native::key(c);
  s.hands = hands;
  s.recipes[0] = ubc::make_crafting_state(id);
  s.recipes[0].evaluated = true;
  s.recipes[0].known = true;
  s.recipes[0].knowledge_read_valid = true;
  s.recipes[0].generation = ubc_native::generation;
  return s;
}

ubc::StationRecipeHands bind_dialog_hands(WorldFixture& wf, bool is_dndr,
                                          ubc::crafting_catalog::Station kind) {
  ubc::StationRecipeHands hands{};
  hands.interact_item_known = true;
  hands.left_slot_known = true;
  hands.right_slot_known = true;
  auto make_hand_obj = [&](std::uint32_t obj, int sym) {
    wf.image.block(obj, 0x340);
    wf.image.put(obj, ubc::hand_detail::item_vtable);
    wf.image.put(obj + 4, 1);
    wf.image.put(obj + 0x154, 1);
    wf.image.put(obj + 0x158, ubc::mixed_hotsteel::item_multi);
    wf.image.put(obj + 0x32c, 1);
    wf.image.put(obj + 0x330, static_cast<std::uint32_t>(sym));
  };
  if (kind == ubc::crafting_catalog::Station::alchemy) {
    const int flask_sym = is_dndr ? static_cast<int>(ubc::dndr::flask) : 16604;
    make_hand_obj(0x01300000, flask_sym);
    wf.image.put(WorldFixture::hero + 0x968, 0x01300000);
    wf.image.put(WorldFixture::right_slot + 0x30, 0x01300000);
    hands.interact_item = 0x01300000;
    hands.hands.right = {1, flask_sym, 1, 0x01300000};
  } else if (kind == ubc::crafting_catalog::Station::anvil) {
    if (is_dndr) {
      make_hand_obj(0x01300000, ubc::dndr::anvil::hot);
      make_hand_obj(0x01301000, ubc::dndr::anvil::hammer);
      wf.image.put(WorldFixture::hero + 0x968, 0x01300000);
      wf.image.put(WorldFixture::left_slot + 0x30, 0x01300000);
      wf.image.put(WorldFixture::right_slot + 0x30, 0x01301000);
      wf.image.put(WorldFixture::right_slot + 0x18, 1);
      hands.interact_item = 0x01300000;
      hands.right_tmp_level = 1;
      hands.hands.left = {1, ubc::dndr::anvil::hot, 1, 0x01300000};
      hands.hands.right = {1, ubc::dndr::anvil::hammer, 1, 0x01301000};
    } else {
      make_hand_obj(0x01300000, 16666);
      make_hand_obj(0x01301000, 16435);
      wf.image.put(WorldFixture::hero + 0x968, 0x01301000);
      wf.image.put(WorldFixture::left_slot + 0x30, 0x01300000);
      wf.image.put(WorldFixture::left_slot + 0x18, 1);
      wf.image.put(WorldFixture::right_slot + 0x30, 0x01301000);
      wf.image.put(WorldFixture::right_slot + 0x18, 1);
      hands.interact_item = 0x01301000;
      hands.left_tmp_level = 1;
      hands.right_tmp_level = 1;
      hands.hands.left = {1, 16666, 1, 0x01300000};
      hands.hands.right = {1, 16435, 1, 0x01301000};
    }
  }
  wf.equip_extra_item(0x01302000, 999);
  return hands;
}

// Execute one dialog-station prepare_ingredient_inventory scenario.
ubc::InventoryPreparation
run_dialog_unpack(const Files& files, bool is_dndr, const ModuleConfig& cfg,
                  ubc::crafting_catalog::Station kind, ubc::crafting_catalog::RecipeId recipe_id,
                  const std::vector<WorldFixture::ListedItem>& listed, const std::string& packed,
                  WorldFixture* out_world = nullptr) {
  WorldFixture wf(files, is_dndr, cfg, true, kind);
  wf.set_inventory(listed, packed);
  const auto hands = bind_dialog_hands(wf, is_dndr, kind);
  wf.activate();
  const auto c = ubc_native::context();
  CHECK(c.valid && c.kind == kind, "dialog context is bound for unpack test");
  host.hands = hands;
  host.snapshot = make_snapshot(c, recipe_id, hands);
  const auto res = ubc_native::prepare_ingredient_inventory(c, host.snapshot);
  if (out_world)
    *out_world = std::move(wf);
  return res;
}

// Execute one DNdR animation-station prepare_animation_inventory scenario.
ubc::InventoryPreparation run_animation_unpack(const Files& files, const ModuleConfig& cfg,
                                               const ubc::dndr::forge::StationProfile& profile,
                                               std::uint32_t category,
                                               const std::string& extra_packed = "RING:1E") {
  const auto kind = profile.kind == ubc::dndr::forge::Station::forge
                        ? ubc::crafting_catalog::Station::forge
                        : ubc::crafting_catalog::Station::stove;
  WorldFixture wf(files, true, cfg, false, kind);
  const std::string packed = extra_packed + "," + std::string(profile.items[0].name) + ":4,QUEST:1";
  wf.set_inventory(
      {{profile.items[0].symbol, 2, category, ubc::mixed_hotsteel::item_multi | category},
       {123, 5, 1, ubc::mixed_hotsteel::item_multi | 1}},
      packed);
  wf.equip_extra_item(0x01302000, 999);
  wf.activate();
  auto c = ubc_native::context();
  CHECK(!c.valid && c.identity_known && !c.station,
        "animation station starts with free hero (hero+0x964 == 0)");
  c.station = WorldFixture::mob;
  c.kind = kind;
  const auto res = ubc_native::prepare_animation_inventory(c, profile.items, [] { return true; });
  if (res == ubc::InventoryPreparation::prepared) {
    CHECK(wf.listed_amount(0) == 6, "animation unpack merges listed + packed exactly");
    CHECK(wf.listed_amount(1) == 5, "unrelated listed stack stays untouched");
    CHECK(wf.current_pack() == extra_packed + ",QUEST:1",
          "unrelated packed tokens remain byte-identical");
  }
  return res;
}

void test_befund_a_and_matrix(const Files& files) {
  namespace cat = ubc::crafting_catalog;
  using Result = ubc::InventoryPreparation;
  const auto dndr_alc = 0x10001u; // Healing essence: ITPL_HEALTH_HERB_01 (7007) + ITMI_FLASK (6906)
  const auto dndr_anv = 0x15001u; // Sword: ITMISWORDRAWHOT (6913)
  const auto lh_alc = cat::recipes[1].id; // Heiltrank Stufe 1 (ITPL_HEALTH_HERB_01 + ITMI_FLASK)
  const auto lh_anv = cat::recipes[cat::anvil_begin].id;

  const std::vector<WorldFixture::ListedItem> dndr_alc_inv{
      {7007, 2, 32, ubc::mixed_hotsteel::item_multi | 32},
      {123, 3, 1, ubc::mixed_hotsteel::item_multi | 1}};
  const std::vector<WorldFixture::ListedItem> dndr_anv_inv{
      {6913, 1, 1, ubc::mixed_hotsteel::item_multi | 1},
      {123, 3, 1, ubc::mixed_hotsteel::item_multi | 1}};
  const std::vector<WorldFixture::ListedItem> lh_alc_inv{
      {16714, 2, 32, ubc::mixed_hotsteel::item_multi | 32},
      {123, 3, 1, ubc::mixed_hotsteel::item_multi | 1}};
  const std::vector<WorldFixture::ListedItem> lh_anv_inv{
      {16611, 1, 1, ubc::mixed_hotsteel::item_multi | 1},
      {123, 3, 1, ubc::mixed_hotsteel::item_multi | 1}};

  // --- Befund A core: DNdR without zBugFixes and without zParserExtender ---
  {
    const ModuleConfig plain_dndr{ModState::absent, ModState::absent, ModState::verified};
    WorldFixture wf(files, true, plain_dndr, true, cat::Station::alchemy);
    const auto r_alc =
        run_dialog_unpack(files, true, plain_dndr, cat::Station::alchemy, dndr_alc, dndr_alc_inv,
                          "RING:1E,ITPL_HEALTH_HERB_01:5,QUEST:1", &wf);
    CHECK(r_alc == Result::prepared && host.calls.size() == 1 && wf.listed_amount(0) == 7 &&
              wf.listed_amount(1) == 3 && wf.current_pack() == "RING:1E,QUEST:1" &&
              count_events("module_untested") == 0,
          "DNdR alchemy without zBug/ZPE merges mixed ingredient via direct create_from_pack");

    const auto r_anv = run_dialog_unpack(files, true, plain_dndr, cat::Station::anvil, dndr_anv,
                                         dndr_anv_inv, "RING:1E,ITMISWORDRAWHOT:4,QUEST:1", &wf);
    CHECK(r_anv == Result::prepared && host.calls.size() == 1 && wf.listed_amount(0) == 5 &&
              wf.current_pack() == "RING:1E,QUEST:1",
          "DNdR anvil without zBug/ZPE merges mixed ITMISWORDRAWHOT");

    const auto r_forge = run_animation_unpack(files, plain_dndr, ubc::dndr::forge::smithy, 1);
    CHECK(r_forge == Result::prepared && host.calls.size() == 1,
          "DNdR forge without zBug/ZPE merges mixed ITMISWORDRAW");

    const auto r_pan = run_animation_unpack(files, plain_dndr, ubc::dndr::forge::pan, 32);
    CHECK(r_pan == Result::prepared && host.calls.size() == 1,
          "DNdR pan without zBug/ZPE merges mixed ITFOMUTTONRAW");

    const auto r_stove = run_animation_unpack(files, plain_dndr, ubc::dndr::forge::stove, 32);
    CHECK(r_stove == Result::prepared && host.calls.size() == 1,
          "DNdR stove without zBug/ZPE merges mixed ITFOMUTTONRAW");

    // Both input (ITMISWORDRAW 2+4) and output (ITMISWORDRAWHOT 1+10) mixed simultaneously:
    // prepare_animation_inventory unpacks only items[0] and leaves mixed output intact.
    {
      WorldFixture anim(files, true, plain_dndr, false, cat::Station::forge);
      anim.set_inventory({{ubc::dndr::forge::cold, 2, 1, ubc::mixed_hotsteel::item_multi | 1},
                          {ubc::dndr::forge::hot, 1, 1, ubc::mixed_hotsteel::item_multi | 1}},
                         "ITMISWORDRAW:4,ITMISWORDRAWHOT:10");
      anim.activate();
      auto c = ubc_native::context();
      c.station = WorldFixture::mob;
      c.kind = cat::Station::forge;
      const auto r_both_mixed = ubc_native::prepare_animation_inventory(
          c, ubc::dndr::forge::smithy.items, [] { return true; });
      CHECK(r_both_mixed == Result::prepared && host.calls.size() == 1 &&
                anim.listed_amount(0) == 6 && anim.listed_amount(1) == 1 &&
                anim.current_pack() == "ITMISWORDRAWHOT:10",
            "animation unpack merges only mixed input while preserving mixed output");
    }
  }

  // --- Multiple mixed ingredients in a single DNdR visit (Lou's Hammer, 0x14001) ---
  {
    const ModuleConfig plain_dndr{ModState::absent, ModState::absent, ModState::verified};
    const std::vector<WorldFixture::ListedItem> multi{
        {6999, 1, 32, ubc::mixed_hotsteel::item_multi | 32}, // ITPL_SWAMPHERB
        {6997, 2, 32, ubc::mixed_hotsteel::item_multi | 32}, // ITPL_BEET
        {6906, 1, 1, ubc::mixed_hotsteel::item_multi | 1},   // ITMI_FLASK
        {123, 9, 1, ubc::mixed_hotsteel::item_multi | 1},    // unrelated
    };
    WorldFixture wf(files, true, plain_dndr, true, cat::Station::alchemy);
    const auto r =
        run_dialog_unpack(files, true, plain_dndr, cat::Station::alchemy, 0x14001u, multi,
                          "RING:1E,ITPL_SWAMPHERB:3,ITPL_BEET:5,ITMI_FLASK:4,QUEST:1", &wf);
    CHECK(r == Result::prepared && host.calls.size() == 3,
          "DNdR multi-ingredient visit merges all three mixed ingredients in one visit");
    CHECK(wf.listed_amount(0) == 4 && wf.listed_amount(1) == 7 && wf.listed_amount(2) == 5 &&
              wf.listed_amount(3) == 9 && wf.current_pack() == "RING:1E,QUEST:1",
          "before/after inventory balance across 3 mixed ingredients is exact");
    // Same visit does not unpack a second time.
    host.image = &wf.image;
    const auto second =
        ubc_native::prepare_ingredient_inventory(ubc_native::context(), host.snapshot);
    CHECK(second == Result::untouched && host.calls.size() == 3,
          "repeated call in same visit stays untouched");
  }

  // --- Full module combination matrix in DNdR AND L'Hiver (functional rule) ---
  struct Case {
    const char* name;
    ModuleConfig cfg;
    bool dndr_ok;
    bool lhiver_ok;
    int expected_reject_stage;
    unsigned expected_untested;
  };
  const std::vector<Case> matrix{
      {"neither loaded",
       {ModState::absent, ModState::absent, ModState::verified, false, false},
       true,
       true,
       0,
       0},
      {"only zBugFixes (unpatched)",
       {ModState::verified, ModState::absent, ModState::verified, false, false},
       true,
       true,
       0,
       0},
      {"only zBugFixes (patched)",
       {ModState::verified, ModState::absent, ModState::verified, true, false},
       true,
       true,
       0,
       0},
      {"only zParserExtender (unpatched)",
       {ModState::absent, ModState::verified, ModState::verified, false, false},
       true,
       true,
       0,
       0},
      {"only zParserExtender (patched)",
       {ModState::absent, ModState::verified, ModState::verified, false, true},
       true,
       true,
       0,
       0},
      {"both loaded (unpatched)",
       {ModState::verified, ModState::verified, ModState::verified, false, false},
       true,
       true,
       0,
       0},
      {"both loaded (patched)",
       {ModState::verified, ModState::verified, ModState::verified, true, true},
       true,
       true,
       0,
       0},
      {"unknown zBugFixes alone (unpatched)",
       {ModState::unknown_hash, ModState::absent, ModState::verified, false, false},
       true,
       true,
       0,
       1},
      {"unknown zBugFixes (patched, new size)",
       {ModState::unknown_size, ModState::absent, ModState::verified, true, false},
       true,
       true,
       0,
       1},
      {"unknown zBugFixes + verified ZPE",
       {ModState::unknown_hash, ModState::verified, ModState::verified, true, true},
       true,
       true,
       0,
       1},
      {"unknown zParserExtender alone (new size, patched)",
       {ModState::absent, ModState::unknown_size, ModState::verified, false, true},
       true,
       true,
       0,
       1},
      {"verified zBugFixes + unknown zParserExtender",
       {ModState::verified, ModState::unknown_hash, ModState::verified, true, true},
       true,
       true,
       0,
       1},
      {"both unknown (patched)",
       {ModState::unknown_hash, ModState::unknown_size, ModState::verified, true, true},
       true,
       true,
       0,
       2},
      {"DX7 (no g2a_avx2.dll)",
       {ModState::absent, ModState::absent, ModState::absent, false, false},
       true,
       true,
       0,
       0},
      {"both + DX7 (no g2a_avx2.dll)",
       {ModState::verified, ModState::verified, ModState::absent, true, true},
       true,
       true,
       0,
       0},
      {"unknown g2a_avx2.dll (hash)",
       {ModState::absent, ModState::absent, ModState::unknown_hash, false, false},
       true,
       true,
       0,
       1},
      {"unknown g2a_avx2.dll (size)",
       {ModState::absent, ModState::absent, ModState::unknown_size, false, false},
       true,
       true,
       0,
       1},
      {"unknown shw32.dll (hash)",
       {ModState::absent, ModState::absent, ModState::verified, false, false,
        ModState::unknown_hash, ModState::verified},
       true,
       true,
       0,
       1},
      {"unknown shw32.dll (size)",
       {ModState::absent, ModState::absent, ModState::verified, false, false,
        ModState::unknown_size, ModState::verified},
       true,
       true,
       0,
       1},
      {"unknown msvcr100.dll (hash)",
       {ModState::absent, ModState::absent, ModState::verified, false, false, ModState::verified,
        ModState::unknown_hash},
       true,
       true,
       0,
       1},
      {"unknown msvcr100.dll (size)",
       {ModState::absent, ModState::absent, ModState::verified, false, false, ModState::verified,
        ModState::unknown_size},
       true,
       true,
       0,
       1},
      {"patched create_from_pack while zBugFixes absent",
       {ModState::absent, ModState::absent, ModState::verified, true, false},
       false,
       false,
       2,
       0},
      {"patched CreateItem/DoStack while ZPE absent",
       {ModState::absent, ModState::absent, ModState::verified, false, true},
       false,
       false,
       5,
       0},
  };

  for (const auto& tc : matrix) {
    // DNdR Alchemy
    const auto r_da = run_dialog_unpack(files, true, tc.cfg, cat::Station::alchemy, dndr_alc,
                                        dndr_alc_inv, "ITPL_HEALTH_HERB_01:3");
    CHECK((r_da == Result::prepared) == tc.dndr_ok && host.calls.size() == (tc.dndr_ok ? 1u : 0u),
          (std::string("DNdR alchemy: ") + tc.name).c_str());
    if (tc.dndr_ok)
      CHECK(count_events("module_untested") == tc.expected_untested,
            (std::string("DNdR alchemy module_untested count: ") + tc.name).c_str());
    else
      CHECK(r_da == Result::untouched &&
                has_event("ingredient_unpack_route_rejected", tc.expected_reject_stage),
            (std::string("DNdR alchemy rejection stage: ") + tc.name).c_str());

    // DNdR Anvil
    const auto r_danv = run_dialog_unpack(files, true, tc.cfg, cat::Station::anvil, dndr_anv,
                                          dndr_anv_inv, "ITMISWORDRAWHOT:3");
    CHECK((r_danv == Result::prepared) == tc.dndr_ok && host.calls.size() == (tc.dndr_ok ? 1u : 0u),
          (std::string("DNdR anvil: ") + tc.name).c_str());
    if (!tc.dndr_ok)
      CHECK(r_danv == Result::original &&
                has_event("anvil_unpack_route_rejected", tc.expected_reject_stage),
            (std::string("DNdR anvil rejection stage: ") + tc.name).c_str());

    // DNdR Forge (animation route)
    const auto r_df = run_animation_unpack(files, tc.cfg, ubc::dndr::forge::smithy, 1);
    CHECK((r_df == Result::prepared) == tc.dndr_ok && host.calls.size() == (tc.dndr_ok ? 1u : 0u),
          (std::string("DNdR forge: ") + tc.name).c_str());
    if (!tc.dndr_ok)
      CHECK(r_df == Result::original &&
                has_event("ingredient_unpack_route_rejected", tc.expected_reject_stage),
            (std::string("DNdR forge rejection stage: ") + tc.name).c_str());

    // L'Hiver Alchemy
    const auto r_la = run_dialog_unpack(files, false, tc.cfg, cat::Station::alchemy, lh_alc,
                                        lh_alc_inv, "ITPL_HEALTH_HERB_01:3");
    CHECK((r_la == Result::prepared) == tc.lhiver_ok &&
              host.calls.size() == (tc.lhiver_ok ? 1u : 0u),
          (std::string("L'Hiver alchemy: ") + tc.name).c_str());
    if (tc.lhiver_ok)
      CHECK(count_events("module_untested") == tc.expected_untested,
            (std::string("L'Hiver alchemy module_untested count: ") + tc.name).c_str());

    // L'Hiver Anvil
    const auto r_lanv = run_dialog_unpack(files, false, tc.cfg, cat::Station::anvil, lh_anv,
                                          lh_anv_inv, "ITMISWORDRAWHOT:3");
    CHECK((r_lanv == Result::prepared) == tc.lhiver_ok &&
              host.calls.size() == (tc.lhiver_ok ? 1u : 0u),
          (std::string("L'Hiver anvil: ") + tc.name).c_str());
  }

  // --- Exact module_untested metadata check for each of the 5 foreign DLLs ---
  {
    struct ModCheck {
      const char* log_name;
      const wchar_t* wide_name;
      ModuleConfig cfg;
    };
    const std::array<ModCheck, 5> per_mod{{
        {"ZBUGFIXES.DLL",
         L"ZBUGFIXES.DLL",
         {ModState::unknown_size, ModState::absent, ModState::verified, true, false}},
        {"zParserExtender.dll",
         L"zParserExtender.dll",
         {ModState::absent, ModState::unknown_size, ModState::verified, false, true}},
        {"shw32.dll",
         L"shw32.dll",
         {ModState::absent, ModState::absent, ModState::verified, false, false,
          ModState::unknown_size, ModState::verified}},
        {"msvcr100.dll",
         L"msvcr100.dll",
         {ModState::absent, ModState::absent, ModState::verified, false, false, ModState::verified,
          ModState::unknown_size}},
        {"g2a_avx2.dll",
         L"g2a_avx2.dll",
         {ModState::absent, ModState::absent, ModState::unknown_size, false, false}},
    }};
    for (const bool is_dndr : {true, false}) {
      for (const auto& mc : per_mod) {
        const auto res = run_dialog_unpack(
            files, is_dndr, mc.cfg, cat::Station::alchemy, is_dndr ? dndr_alc : lh_alc,
            is_dndr ? dndr_alc_inv : lh_alc_inv, "ITPL_HEALTH_HERB_01:3");
        const auto* entry = host.find_module(mc.wide_name);
        CHECK(res == Result::prepared && entry &&
                  has_untested_event(mc.log_name, entry->size, entry->digest) &&
                  count_events("module_untested") == 1,
              (std::string(is_dndr ? "DNdR " : "L'Hiver ") + mc.log_name +
               " logs exact module_untested once")
                  .c_str());
      }
    }
  }

  // --- Foreign entry hooks (E9, FF 25, EB->E9) into loaded module -> PASS ---
  {
    const ModuleConfig plain{ModState::absent, ModState::absent, ModState::verified};
    for (const bool is_dndr : {true, false}) {
      for (const unsigned hook_kind : {0u, 1u, 2u}) {
        WorldFixture wf(files, is_dndr, plain, true, cat::Station::alchemy);
        wf.set_inventory(is_dndr ? dndr_alc_inv : lh_alc_inv, "ITPL_HEALTH_HERB_01:3");
        const auto hands = bind_dialog_hands(wf, is_dndr, cat::Station::alchemy);
        // Load an arbitrary foreign plugin DLL (not on any hardcoded list).
        wf.image.block(WorldFixture::foreign_base, 0x20000);
        host.load_module(L"FOREIGN_PLUGIN.DLL", WorldFixture::foreign_base, 0x20000, {});
        const std::uint32_t foreign_fn = WorldFixture::foreign_base + 0x4000;
        if (hook_kind == 0) {
          wf.image.patch_jmp(0x70f860, foreign_fn);
        } else if (hook_kind == 1) {
          constexpr std::uint32_t ptr_slot = WorldFixture::foreign_base + 0x2000;
          wf.image.put(ptr_slot, foreign_fn);
          wf.image.at(0x70f860, 6)[0] = 0xff;
          wf.image.at(0x70f860, 6)[1] = 0x25;
          wf.image.put(0x70f862, ptr_slot);
        } else {
          wf.image.at(0x70f860, 2)[0] = 0xeb;
          wf.image.at(0x70f860, 2)[1] = static_cast<std::uint8_t>(-7);
          wf.image.patch_jmp(0x70f860 - 5, foreign_fn);
        }
        // Also install a foreign entry hook on an engine complete function (0x7092c0)
        // and on renderer WorldAddVob/WorldRemoveVob (0x7800c0, 0x780990).
        wf.image.patch_jmp(0x7092c0, foreign_fn + 0x100);
        wf.image.patch_jmp(0x7800c0, foreign_fn + 0x200);
        wf.image.patch_jmp(0x780990, foreign_fn + 0x300);
        wf.activate();
        const auto c = ubc_native::context();
        host.hands = hands;
        host.snapshot = make_snapshot(c, is_dndr ? dndr_alc : lh_alc, hands);
        const auto res = ubc_native::prepare_ingredient_inventory(c, host.snapshot);
        CHECK(res == Result::prepared && host.calls.size() == 1 && wf.listed_amount(0) == 5,
              "foreign entry hook (E9/FF25/EB->E9) into loaded executable module passes");
      }
    }
  }

  // --- Targets outside any loaded executable image -> REJECT ---
  {
    const ModuleConfig plain{ModState::absent, ModState::absent, ModState::verified};
    constexpr std::uint32_t non_image = 0x01900000;
    struct BadTarget {
      const char* label;
      int stage;
      unsigned kind;
    };
    const std::array<BadTarget, 9> bad_targets{{
        {"0x70f860+0x2c -> non-image", 2, 0},
        {"0x70f860 E9 -> non-image", 2, 1},
        {"0x70f860 FF25 -> non-image", 2, 2},
        {"0x70f860 E9 -> non-executable PE header", 2, 3},
        {"0x76fde0+159 -> non-image", 5, 4},
        {"0x7926fc -> non-image", 5, 5},
        {"0x82e30c IAT -> non-image", 5, 6},
        {"0x83c758 vslot -> non-image", 7, 7},
        {"0x7800c0 renderer hook -> non-image", 10, 8},
    }};
    for (const auto& bt : bad_targets) {
      WorldFixture wf(files, true, plain, true, cat::Station::alchemy);
      wf.set_inventory(dndr_alc_inv, "ITPL_HEALTH_HERB_01:3");
      const auto hands = bind_dialog_hands(wf, true, cat::Station::alchemy);
      wf.image.block(WorldFixture::foreign_base, 0x20000);
      host.load_module(L"FOREIGN_PLUGIN.DLL", WorldFixture::foreign_base, 0x20000, {});
      switch (bt.kind) {
      case 0:
        wf.image.patch_call(0x70f860 + 0x2c, non_image);
        break;
      case 1:
        wf.image.patch_jmp(0x70f860, non_image);
        break;
      case 2: {
        constexpr std::uint32_t slot = WorldFixture::foreign_base + 0x2000;
        wf.image.put(slot, non_image);
        wf.image.at(0x70f860, 6)[0] = 0xff;
        wf.image.at(0x70f860, 6)[1] = 0x25;
        wf.image.put(0x70f862, slot);
        break;
      }
      case 3:
        wf.image.patch_jmp(0x70f860, WorldFixture::foreign_base + 0x100);
        break;
      case 4:
        wf.image.patch_call(0x76fde0 + 159, non_image);
        break;
      case 5:
        wf.image.patch_call(0x7926fc, non_image);
        break;
      case 6:
        wf.image.ensure_put(0x82e30c, non_image);
        break;
      case 7:
        wf.image.ensure_put(0x83c758, non_image);
        break;
      case 8:
        wf.image.patch_jmp(0x7800c0, non_image);
        break;
      }
      wf.activate();
      const auto c = ubc_native::context();
      host.hands = hands;
      host.snapshot = make_snapshot(c, dndr_alc, hands);
      const auto res = ubc_native::prepare_ingredient_inventory(c, host.snapshot);
      CHECK(res == Result::untouched && host.calls.empty() &&
                has_event("ingredient_unpack_route_rejected", bt.stage),
            (std::string("non-image target rejected: ") + bt.label).c_str());
    }
  }

  // --- Simulated balance mismatch -> uncertain, warning/lock, unlock after load ---
  {
    const ModuleConfig unknown_all{ModState::unknown_hash, ModState::unknown_size,
                                   ModState::unknown_hash, true, true};
    for (const bool is_dndr : {true, false}) {
      for (const auto fault :
           {BalanceFault::short_merge, BalanceFault::corrupt_other, BalanceFault::leftover_token}) {
        WorldFixture wf(files, is_dndr, unknown_all, true, cat::Station::alchemy);
        const auto& inv = is_dndr ? dndr_alc_inv : lh_alc_inv;
        const auto rec_id = is_dndr ? dndr_alc : lh_alc;
        wf.set_inventory(inv, "RING:1E,ITPL_HEALTH_HERB_01:3,QUEST:1");
        const auto hands = bind_dialog_hands(wf, is_dndr, cat::Station::alchemy);
        wf.activate();
        host.balance_fault = fault;
        const auto c = ubc_native::context();
        host.hands = hands;
        host.snapshot = make_snapshot(c, rec_id, hands);
        const auto res = ubc_native::prepare_ingredient_inventory(c, host.snapshot);
        CHECK(res == Result::uncertain && host.calls.size() == 1,
              "simulated balance mismatch after unpack yields Result::uncertain");
        ubc_native::result_guard.fail(ubc::CraftingResultIssue::inventory_unpack);
        CHECK(ubc_native::result_guard.unpack_locked() &&
                  !ubc_native::result_guard.permits_next() &&
                  ubc_native::result_guard.issue() == ubc::CraftingResultIssue::inventory_unpack,
              "Result::uncertain locks batch crafting until save load");
        // Repeated attempt before save load remains uncertain and makes no additional call.
        const auto again = ubc_native::prepare_ingredient_inventory(c, host.snapshot);
        CHECK(again == Result::uncertain && host.calls.size() == 1,
              "locked visit refuses further unpack calls before save load");
        // Simulate save load: unlocks guard and resets visit state.
        ubc_native::result_guard.inventory_loaded();
        ubc_native::reset_ingredient_inventory();
        CHECK(!ubc_native::result_guard.unpack_locked() && ubc_native::result_guard.permits_next(),
              "save load clears unpack lock");
        // Clean inventory after load succeeds again.
        host.balance_fault = BalanceFault::none;
        wf.set_inventory(inv, "RING:1E,ITPL_HEALTH_HERB_01:3,QUEST:1");
        const auto recovered = ubc_native::prepare_ingredient_inventory(c, host.snapshot);
        CHECK(recovered == Result::prepared && host.calls.size() == 2 && wf.listed_amount(0) == 5,
              "unpack succeeds again after save load and clean inventory");
      }
    }
  }

  // --- Module loaded between first check and call ---
  {
    // Case A: absent at startup initialize_end_compatibility(), loaded before station call.
    const ModuleConfig plain{ModState::absent, ModState::absent, ModState::verified};
    WorldFixture wf(files, false, plain, true, cat::Station::alchemy);
    wf.set_inventory(lh_alc_inv, "ITPL_HEALTH_HERB_01:3");
    const auto hands = bind_dialog_hands(wf, false, cat::Station::alchemy);
    wf.activate(); // initialize_end_compatibility() runs with ZBUGFIXES.DLL absent
    CHECK(!ubc_native::end_zbug_module.observed() && count_events("module_untested") == 0,
          "absent zBugFixes at startup is not latched");
    // Now load an unknown ZBUGFIXES.DLL and patch 0x70f860+0x2c before prepare_ingredient_inventory.
    files.zbug.load(wf.image, WorldFixture::zbug_base);
    auto new_digest = ubc::zbug_end_compat::zbug_file_sha256;
    new_digest[0] ^= 0x55;
    const auto new_size = ubc::zbug_end_compat::zbug_image_size + 0x1000;
    resize_pe_image(wf.image, WorldFixture::zbug_base, new_size);
    host.load_module(L"ZBUGFIXES.DLL", WorldFixture::zbug_base, new_size, new_digest);
    wf.image.patch_call(0x70f860 + 0x2c, WorldFixture::zbug_base + 0x12340);
    const auto c = ubc_native::context();
    host.hands = hands;
    host.snapshot = make_snapshot(c, lh_alc, hands);
    const auto res = ubc_native::prepare_ingredient_inventory(c, host.snapshot);
    CHECK(res == Result::prepared && host.calls.size() == 1 &&
              has_untested_event("ZBUGFIXES.DLL", new_size, new_digest),
          "late-loaded module between startup check and call is observed and passes");
  }
  {
    // Case B: absent at stage 1 of bind_ingredient, loaded mid-check before stage 9 -> rejects
    // at stage 9 with 0 calls, then next fresh call observes it consistently and passes.
    const ModuleConfig plain{ModState::absent, ModState::absent, ModState::verified};
    WorldFixture wf(files, true, plain, true, cat::Station::alchemy);
    wf.set_inventory(dndr_alc_inv, "ITPL_HEALTH_HERB_01:3");
    const auto hands = bind_dialog_hands(wf, true, cat::Station::alchemy);
    wf.activate();
    static WorldFixture* active_wf = nullptr;
    static const Files* active_files = nullptr;
    static ubc::lhiver::Digest late_digest{};
    active_wf = &wf;
    active_files = &files;
    late_digest = ubc::zbug_end_compat::zbug_file_sha256;
    late_digest[0] ^= 0x77;
    host.on_copy = [](std::uint32_t addr, std::size_t) {
      if (addr == 0x7800c0) {
        host.on_copy = nullptr;
        active_files->zbug.load(active_wf->image, WorldFixture::zbug_base);
        host.load_module(L"ZBUGFIXES.DLL", WorldFixture::zbug_base,
                         ubc::zbug_end_compat::zbug_image_size, late_digest);
      }
    };
    const auto c = ubc_native::context();
    host.hands = hands;
    host.snapshot = make_snapshot(c, dndr_alc, hands);
    const auto mid_res = ubc_native::prepare_ingredient_inventory(c, host.snapshot);
    CHECK(mid_res == Result::untouched && host.calls.empty() &&
              has_event("ingredient_unpack_route_rejected", 9),
          "module loaded mid-verification is caught by stage-9 stability check");
    // Fresh call after the module finished loading now succeeds cleanly.
    ubc_native::leave_ingredient_inventory();
    const auto retry_res = ubc_native::prepare_ingredient_inventory(c, host.snapshot);
    CHECK(
        retry_res == Result::prepared && host.calls.size() == 1 &&
            has_untested_event("ZBUGFIXES.DLL", ubc::zbug_end_compat::zbug_image_size, late_digest),
        "fresh call after mid-check module load passes with single module_untested");
  }

  // --- Occupied animation mob guard remains intact ---
  {
    const ModuleConfig plain_dndr{ModState::absent, ModState::absent, ModState::verified};
    WorldFixture wf(files, true, plain_dndr, false, cat::Station::forge);
    wf.set_inventory({{ubc::dndr::forge::cold, 2, 1, ubc::mixed_hotsteel::item_multi | 1}},
                     "ITMISWORDRAW:4");
    wf.image.put(WorldFixture::hero + 0x964, WorldFixture::mob);
    wf.activate();
    auto c = ubc_native::context();
    c.station = WorldFixture::mob;
    c.kind = cat::Station::forge;
    const auto r = ubc_native::prepare_animation_inventory(c, ubc::dndr::forge::smithy.items,
                                                           [] { return true; });
    CHECK(r == Result::original && host.calls.empty() &&
              has_event("ingredient_unpack_route_rejected", 5),
          "animation route rejects occupied hero+0x964 at stage 5");
  }
}
} // namespace unpack_host

int main(int argc, char** argv) {
  if (argc != 10 || std::strcmp(argv[1], "--local-files") != 0) {
    std::fprintf(stderr,
                 "Usage: %s --local-files EXE LHIVER_MOD ZBUG SHW32 CRT ZPE RENDERER DNDR_DAT\n",
                 argv[0]);
    return 2;
  }
  const unpack_host::Files files(argv[2], argv[3], argv[4], argv[5], argv[6], argv[7], argv[8],
                                 argv[9]);
  unpack_host::test_befund_a_and_matrix(files);
  std::printf("IngredientUnpackHost: %u checks, %u failures\n", unpack_host::checks,
              unpack_host::failures);
  return unpack_host::failures ? 1 : 0;
}
