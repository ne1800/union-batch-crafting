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
#include <optional>
#include <string>
#include <vector>

#include "ubc/core/crafting_result.hpp"
#include "ubc/core/crafting_session.hpp"
#include "ubc/engine/windows_module_identity.hpp"
#include "ubc/stations/alchemy/alchemy_extra_dependencies.hpp"
#include "ubc/stations/bow/bow_item_native.hpp"
#include "ubc/stations/bow/bow_item_renderer.hpp"
#include "ubc/stations/forge/forge_stock.hpp"
#include "ubc/stations/ingredient_constructor.hpp"
#include "ubc/stations/mixed_hotsteel.hpp"
#include "../../../src/plugin/crafting/inventory_unpack_windows.hpp"
#include "../../../src/plugin/crafting/forge_input_slot.hpp"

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
  std::vector<std::uint8_t> table_bytes, sorted_bytes, symbol_bytes, pool_bytes, code_bytes;
  std::map<std::string, std::uint32_t> name_to_symbol;
  static constexpr std::uint32_t table_base = 0x20000000;
  static constexpr std::uint32_t symbols_base = 0x21000000;
  static constexpr std::uint32_t sorted_base = 0x22000000;
  static constexpr std::uint32_t code_base = 0x24000000;
  static constexpr std::uint32_t pool_base = 0x28000000;

  std::uint32_t find_symbol(const std::string& name) const noexcept {
    const auto it = name_to_symbol.find(name);
    return it == name_to_symbol.end() ? UINT32_MAX : it->second;
  }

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
    const auto sorted_len = static_cast<std::size_t>(symbol_count) * 4u;
    if (p > data.size() || sorted_len > data.size() - p)
      std::abort();
    sorted_bytes.assign(data.begin() + static_cast<std::ptrdiff_t>(p),
                        data.begin() + static_cast<std::ptrdiff_t>(p + sorted_len));
    p += sorted_len;
    name_to_symbol.clear();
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
        name_to_symbol[name] = i;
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
    img.blocks[sorted_base] = sorted_bytes;
    img.blocks[symbols_base] = symbol_bytes;
    img.blocks[code_base] = code_bytes;
    img.blocks[pool_base] = pool_bytes;
    // Note: game_parser (0xAB40C0) and information_manager (0xAAC458) are inside
    // the contiguous Gothic2.exe block (0x400000..0xB52000), so use image.put directly.
    img.put(ubc::lhiver::game_parser + 0x18, table_base);
    img.put(ubc::lhiver::game_parser + 0x1c, symbol_count);
    img.put(ubc::lhiver::game_parser + 0x20, symbol_count);
    img.put(ubc::lhiver::game_parser + 0x24, sorted_base);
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

enum class BalanceFault {
  none,
  short_merge,
  corrupt_other,
  leftover_token,
  pure_wrong_pos,
  pure_dup_node,
};

struct HostState {
  Image* image = nullptr;
  const DatImage* dat = nullptr;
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
  std::uint32_t next_unpack_node = 0x01180000;
  std::uint32_t next_unpack_item = 0x01280000;
  std::uint32_t private_trampoline_base = 0;
  std::uint32_t private_trampoline_size = 0;
  std::uint32_t private_trampoline_protect = PAGE_EXECUTE_READWRITE;
  bool private_trampoline_logged = false;
  std::uint32_t end_hook_trampoline = 0;
  unsigned category_calls = 0, missing_lookups = 0;
  bool insert_at_head = true;
  bool use_real_edition_capture = false;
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
    private_trampoline_base = 0;
    private_trampoline_size = 0;
    private_trampoline_protect = PAGE_EXECUTE_READWRITE;
    private_trampoline_logged = false;
    end_hook_trampoline = 0;
    for (auto& m : modules) {
      m.loaded = false;
      m.base = 0;
      m.size = 0;
      m.digest = {};
    }
  }
  void set_private_trampoline(std::uint32_t base, std::uint32_t size,
                              std::uint32_t protect = PAGE_EXECUTE_READWRITE) noexcept {
    private_trampoline_base = base;
    private_trampoline_size = size;
    private_trampoline_protect = protect;
    private_trampoline_logged = false;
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
  bool executable_image_target(
      std::uint32_t target,
      ubc::windows_probe::LoadedModuleIdentity::TrampolineObserver on_private = nullptr) noexcept {
    if (private_trampoline_size && target >= private_trampoline_base &&
        target - private_trampoline_base < private_trampoline_size &&
        private_trampoline_protect != PAGE_EXECUTE_READ &&
        private_trampoline_protect != PAGE_EXECUTE_READWRITE)
      return false;
    if (target >= 0x401000u && target < 0xb52000u)
      return true;
    for (const auto& m : modules)
      if (m.loaded && m.size > 0x1000u && target >= m.base + 0x1000u && target - m.base < m.size)
        return true;
    if (private_trampoline_size && target >= private_trampoline_base &&
        target - private_trampoline_base < private_trampoline_size) {
      if (on_private && !private_trampoline_logged) {
        private_trampoline_logged = true;
        on_private(target, private_trampoline_protect);
      }
      return true;
    }
    return false;
  }
  bool simulate_unpack_category(std::uint32_t fn, std::uint32_t inv) {
    ++category_calls;
    if (!image || !dat || fn != 0x710a20 || inv != hero + 0x668)
      return false;
    std::uint32_t pack_ptr = 0, pack_len = 0;
    if (!image->copy_out(hero + 0x724, &pack_ptr, 4) ||
        !image->copy_out(hero + 0x728, &pack_len, 4))
      return false;
    std::string pack_str(pack_len, '\0');
    if (pack_len && !image->copy_out(pack_ptr, pack_str.data(), pack_len))
      return false;
    if (pack_str.empty())
      return true;

    struct Token {
      std::string name;
      std::uint32_t amount;
    };
    std::vector<Token> tokens;
    std::size_t pos = 0;
    while (pos < pack_str.size()) {
      const auto comma = pack_str.find(',', pos);
      const auto end = comma == std::string::npos ? pack_str.size() : comma;
      const auto colon = pack_str.find(':', pos);
      if (colon == std::string::npos || colon >= end)
        return false;
      const auto name = pack_str.substr(pos, colon - pos);
      const auto amt = static_cast<std::uint32_t>(
          std::strtoul(pack_str.substr(colon + 1, end - colon - 1).c_str(), nullptr, 10));
      tokens.push_back({name, amt});
      if (comma == std::string::npos)
        break;
      pos = comma + 1;
    }

    if (balance_fault == BalanceFault::leftover_token) {
      const std::string leftover = tokens.back().name + ":" + std::to_string(tokens.back().amount);
      const auto new_addr = next_pack_addr;
      next_pack_addr += 0x1000;
      image->put_text(new_addr, leftover);
      image->put(hero + 0x724, new_addr);
      image->put(hero + 0x728, static_cast<std::uint32_t>(leftover.size()));
      image->put(hero + 0x72c, static_cast<std::uint32_t>(leftover.size()));
    } else {
      image->put(hero + 0x724, 0u);
      image->put(hero + 0x728, 0u);
      image->put(hero + 0x72c, 0u);
    }

    bool corrupted_other = false;
    for (std::size_t ti = 0; ti < tokens.size(); ++ti) {
      const auto sym_id = dat->find_symbol(tokens[ti].name);
      if (sym_id == UINT32_MAX)
        return false;
      const auto delta =
          (balance_fault == BalanceFault::short_merge && ti == 0 && tokens[ti].amount > 1)
              ? tokens[ti].amount - 1u
              : tokens[ti].amount;
      std::uint32_t head = 0;
      if (!image->copy_out(hero + 0x718, &head, 4))
        return false;
      std::uint32_t node = head, tail = 0;
      bool merged = false;
      while (node) {
        std::uint32_t obj = 0, next_node = 0, s = 0, amt = 0;
        if (!image->copy_out(node + 4, &obj, 4) || !image->copy_out(node + 8, &next_node, 4) ||
            !image->copy_out(obj + 0x330, &s, 4) || !image->copy_out(obj + 0x32c, &amt, 4))
          return false;
        if (s == sym_id) {
          image->put(obj + 0x32c, amt + delta);
          merged = true;
        } else if (balance_fault == BalanceFault::corrupt_other && !corrupted_other) {
          image->put(obj + 0x32c, amt + 1u);
          corrupted_other = true;
        }
        tail = node;
        node = next_node;
      }
      if (!merged) {
        const auto new_node = next_unpack_node;
        const auto new_item = next_unpack_item;
        next_unpack_node += 16u;
        next_unpack_item += 0x400u;
        image->block(new_node, 12);
        image->put(new_node + 4, new_item);
        image->put(new_node + 8, 0u);
        image->block(new_item, 0x340);
        image->put(new_item, ubc::hand_detail::item_vtable);
        image->put(new_item + 4, 1);
        image->put(new_item + 0x154, 1);
        image->put(new_item + 0x158, ubc::mixed_hotsteel::item_multi | 1u);
        image->put(new_item + 0x32c, delta);
        image->put(new_item + 0x330, sym_id);
        if (tail)
          image->put(tail + 8, new_node);
        else
          image->put(hero + 0x718, new_node);
      }
    }
    return true;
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

    // Find matching listed oCItem by symbol name and merge amount; if not listed yet, insert new node.
    std::uint32_t head = 0;
    if (!image->copy_out(hero + 0x718, &head, 4))
      return 0;
    std::uint32_t node = head, tail = 0;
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
      tail = node;
      node = next_node;
    }
    if (!merged_obj && dat) {
      const auto sym_id = dat->find_symbol(item_name);
      if (sym_id == UINT32_MAX)
        return 0;
      const auto new_node = next_unpack_node;
      const auto new_item = next_unpack_item;
      next_unpack_node += 16u;
      next_unpack_item += 0x400u;
      std::uint32_t cat = 1u, flags = ubc::mixed_hotsteel::item_multi | 1u;
      if (const auto* ctor = ubc::ingredient_unpack::constructor(
              ubc::ingredient_unpack::Campaign::edition, static_cast<int>(sym_id))) {
        cat = ctor->category;
        flags = ctor->flags | cat;
      }
      const auto delta =
          balance_fault == BalanceFault::short_merge ? packed_amount - 1u : packed_amount;
      image->block(new_node, 12);
      image->put(new_node + 4, new_item);
      image->block(new_item, 0x340);
      image->put(new_item, ubc::hand_detail::item_vtable);
      image->put(new_item + 4, 1);
      image->put(new_item + 0x154, cat);
      image->put(new_item + 0x158, flags);
      image->put(new_item + 0x32c, delta);
      image->put(new_item + 0x330, sym_id);
      if (balance_fault == BalanceFault::pure_wrong_pos) {
        // Drop existing listed nodes by terminating the newly inserted head node early.
        image->put(new_node + 8, 0u);
        image->put(hero + 0x718, new_node);
      } else if (balance_fault == BalanceFault::pure_dup_node) {
        // Insert a second node referencing the same newly created item object.
        const auto dup_node = next_unpack_node;
        next_unpack_node += 16u;
        image->block(dup_node, 12);
        image->put(dup_node + 4, new_item);
        image->put(dup_node + 8, head);
        image->put(new_node + 8, dup_node);
        image->put(hero + 0x718, new_node);
      } else if (insert_at_head || !tail) {
        image->put(new_node + 8, head);
        image->put(hero + 0x718, new_node);
      } else {
        image->put(new_node + 8, 0u);
        image->put(tail + 8, new_node);
      }
      insert_at_head = !insert_at_head;
      merged_obj = new_item;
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
inline bool target_matches() noexcept { return true; }
inline bool readable(const void* address, std::size_t size, bool executable = false,
                     bool engine = false) noexcept {
  const auto start = reinterpret_cast<std::uintptr_t>(address);
  const auto& image = unpack_host::host.image;
  if (!size || !start || size - 1 > UINT32_MAX - start || !image || !image->at(start, size))
    return false;
  const auto last = start + size - 1;
  return (!engine || (start >= 0x400000u && last < 0xb52000u)) &&
         (!executable || (unpack_host::host.executable_image_target(start) &&
                          unpack_host::host.executable_image_target(last)));
}

inline bool copy_engine_code(void* user, std::uint32_t address, void* out,
                             std::size_t size) noexcept {
  return readable(reinterpret_cast<const void*>(address), size, true, true) &&
         copy_memory(user, address, out, size);
}

template <typename Site, std::size_t N> class Hooks : public windows_probe::Hooks<Site, N> {
public:
  using windows_probe::Hooks<Site, N>::Hooks;
  void* original(std::size_t index) const noexcept {
    if (index == 8 && unpack_host::host.end_hook_trampoline)
      return reinterpret_cast<void*>(
          static_cast<std::uintptr_t>(unpack_host::host.end_hook_trampoline));
    return windows_probe::Hooks<Site, N>::original(index);
  }
};

class LoadedModuleIdentity {
public:
  bool acquire(const wchar_t* name, std::uint32_t expected_size,
               const lhiver::Digest& expected_digest, bool retain_untested = false) noexcept {
    sync_epoch();
    if (attempted_)
      return false;
    auto* entry = unpack_host::host.find_module(name);
    if (!entry || !entry->loaded) {
      ++unpack_host::host.missing_lookups;
      return false;
    }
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
  const char* diagnostic_reason() const noexcept { return nullptr; }
  bool mark_tested_logged() noexcept {
    if (!current() || untested_logged_)
      return false;
    untested_logged_ = true;
    return true;
  }
  bool mark_untested_logged() noexcept {
    sync_epoch();
    if (!valid_ || tested_ || untested_logged_)
      return false;
    untested_logged_ = true;
    return true;
  }
  using TrampolineObserver = windows_probe::LoadedModuleIdentity::TrampolineObserver;
  static bool executable_page(std::uint32_t base, std::uint32_t target) noexcept {
    return target >= base + 0x1000;
  }
  static bool executable_image_target(std::uint32_t target, TrampolineObserver on_private = nullptr,
                                      void (*)() noexcept = nullptr) noexcept {
    return unpack_host::host.executable_image_target(target, on_private);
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

namespace ubc::dndr::forge {
class HostForgeInputSlot {
public:
  using Address = std::uint32_t;
  Address next() const noexcept {
    sync();
    return next_;
  }
  bool owns(Address current, Address hook) const noexcept {
    sync();
    return installed_ && current == hook;
  }
  bool bind(Address address, Address expected, Address hook) noexcept {
    sync();
    if (next_)
      return owns(expected, hook);
    if (!expected || expected == hook || (address % 4u) != 0 || !unpack_host::host.image)
      return false;
    std::uint32_t live = 0;
    if (!unpack_host::host.image->copy_out(address, &live, 4) || live != expected)
      return false;
    unpack_host::host.image->put(address, hook);
    next_ = expected;
    installed_ = true;
    return true;
  }

private:
  void sync() const noexcept {
    if (epoch_ != unpack_host::host.loader_epoch) {
      epoch_ = unpack_host::host.loader_epoch;
      next_ = 0;
      installed_ = false;
    }
  }
  mutable std::uint32_t epoch_ = 0;
  mutable Address next_ = 0;
  mutable bool installed_ = false;
};
} // namespace ubc::dndr::forge

namespace ubc_native::unpack_host_inventory_unpack {
using CreateFromPack = inventory_unpack::CreateFromPack;
using UnpackCategory = inventory_unpack::UnpackCategory;
using inventory_unpack::interrupted;
inline std::uint32_t create(CreateFromPack call, void* inventory, const void* name) {
  return unpack_host::host.simulate_create_from_pack(
      static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(call)),
      static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(inventory)),
      static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(name)));
}
inline bool category(UnpackCategory call, void* inventory) {
  return unpack_host::host.simulate_unpack_category(
      static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(call)),
      static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(inventory)));
}
} // namespace ubc_native::unpack_host_inventory_unpack

#define windows_probe unpack_host_windows
#define GetModuleHandleW unpack_host::get_module_handle_w
#include "../../../src/plugin/crafting/state.cpp"
#include "../../../src/plugin/crafting/context.cpp"
#include "../../../src/plugin/crafting/generic.cpp"
#define inventory_unpack unpack_host_inventory_unpack
#include "../../../src/plugin/crafting/ingredient_unpack.cpp"
#include "../../../src/plugin/crafting/grinding.cpp"
#include "../../../src/plugin/crafting/tobacco.cpp"
#include "../../../src/plugin/crafting/dndr_alchemy.cpp"
#define InputSlot HostForgeInputSlot
#include "../../../src/plugin/crafting/dndr_forge.cpp"
#undef InputSlot
#undef GetModuleHandleW
#undef inventory_unpack
#undef windows_probe

namespace ubc::native_crafting_ammo {
bool healthy() noexcept { return true; }
} // namespace ubc::native_crafting_ammo

namespace ubc_native {
// This isolated unpack host never dispatches a real station interaction.
bool generic_reentry_place(std::uint32_t, std::uint32_t, std::uint32_t) noexcept { return false; }
void generic_reentry_start(std::uint32_t, std::uint32_t) noexcept {}
bool generic_world_input() noexcept { return false; }
bool generic_escape_down() noexcept { return false; }
void generic_cancel_hint() noexcept {}
bool generic_exit_once(const Context&) noexcept { return false; }
bool generic_reentry_interrupted() noexcept { return true; }
bool generic_reentry_action_held() noexcept { return true; }
bool execution_enabled = true;
scat::Station station_kind(cat::Station kind) noexcept {
  return kind == cat::Station::leather ? scat::Station::leatherwork
         : kind == cat::Station::saw   ? scat::Station::saw
                                       : scat::Station::forge;
}
void event(const char* name, int detail, int quantity, const char* fields) noexcept {
  unpack_host::host.events.push_back({name ? name : "", detail, quantity, fields ? fields : ""});
}
void log_grind_check(const ubc::GrindCheck&, int) noexcept {}
void log_tobacco_check(const ubc::GrindCheck&, int) noexcept {}
cpath::Verification cool_runtime_path(bool) noexcept { return {}; }
void initialize_cool(const Context&) noexcept {}
bool late_gate(ubc::GrindCheck*, tobacco::Checks*) noexcept { return true; }
bool amount_identity(void*, std::uint32_t, std::size_t) noexcept { return false; }
bool amount_writable(void*, std::uint32_t, std::size_t) noexcept { return false; }
bool amount_replace(void*, std::uint32_t, const void*, const void*, std::size_t) noexcept {
  return false;
}
void __fastcall observe_end(void*, void*, void*, int) {}
void* __cdecl execute_original_amount(void*) { return nullptr; }
Capture capture(const Context& c, const GrindPreviewLease*, ubc::BowMenuTrace*,
                const PreparedAlchemyRows*) noexcept {
  if (unpack_host::host.use_real_edition_capture && edition_active) {
    Capture out{};
    capture_dndr(out, c, true);
    return out;
  }
  return {unpack_host::host.snapshot, unpack_host::host.hands, 0};
}
} // namespace ubc_native

namespace unpack_host {
struct Files {
  PE exe, zbug, core, crt, zpe, renderer;
  DatImage lhiver_dat, dndr_dat;
  std::optional<DatImage> edition_dat;
  Files(const char* exe_p, const char* lhiver_mod_p, const char* zbug_p, const char* core_p,
        const char* crt_p, const char* zpe_p, const char* renderer_p, const char* dndr_dat_p,
        const char* edition_mod_p = nullptr)
      : exe(exe_p, ubc::station_abi::executable_sha256),
        zbug(zbug_p, ubc::zbug_end_compat::zbug_file_sha256),
        core(core_p, ubc::zbug_end_compat::union_file_sha256), crt(crt_p, xdep::crt_sha256),
        zpe(zpe_p, xdep::parser_extender_sha256), renderer(renderer_p, render::file_sha256),
        lhiver_dat(DatImage::from_vdf(lhiver_mod_p, ubc::lhiver::dat_sha256,
                                      ubc::lhiver::symbol_count, ubc::lhiver::code_length)),
        dndr_dat(DatImage::from_file(dndr_dat_p, ubc::dndr::dat_digest,
                                     ubc::dndr::layout_profile.symbol_count,
                                     ubc::dndr::layout_profile.code_length)) {
    if (edition_mod_p)
      edition_dat.emplace(DatImage::from_vdf(edition_mod_p, ubc::edition::dat_digest,
                                             ubc::edition::layout_profile.symbol_count,
                                             ubc::edition::layout_profile.code_length));
  }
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
  const DatImage* dat = nullptr;
  bool dndr = true;
  bool edition = false;

  static std::uint32_t node_addr(std::size_t i) noexcept {
    return 0x01100000u + static_cast<std::uint32_t>(i) * 16u;
  }
  static std::uint32_t item_addr(std::size_t i) noexcept {
    return 0x01200000u + static_cast<std::uint32_t>(i) * 0x400u;
  }

  WorldFixture(const Files& files, bool is_dndr, const ModuleConfig& cfg, bool dialog_station,
               ubc::crafting_catalog::Station station_kind, bool is_edition = false)
      : dat(is_edition ? &*files.edition_dat : (is_dndr ? &files.dndr_dat : &files.lhiver_dat)),
        dndr(is_dndr), edition(is_edition) {
    // 1. Map the complete Gothic2.exe image as one contiguous block.
    files.exe.load(image, 0x400000);

    // 2. Map DAT symbols + code + parser header.
    dat->map_into(image);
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
          (cfg.zbug == ModState::unknown_hash || cfg.zbug == ModState::unknown_size) ? 0x12340u
                                                                                     : 0x11e30u;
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
    const auto hero_sym = is_edition ? ubc::edition::hero
                          : is_dndr  ? ubc::dndr::hero
                                     : ubc::lhiver::hero_symbol;
    const auto prod_sym = is_edition ? ubc::edition::production
                          : is_dndr  ? ubc::dndr::production
                                     : ubc::lhiver::production_symbol;
    image.put(DatImage::symbol_addr(hero_sym) + 0x1c, hero);
    if (dialog_station) {
      namespace cat = ubc::crafting_catalog;
      const bool at_anvil = station_kind == cat::Station::anvil;
      const bool at_grind = station_kind == cat::Station::grind;
      const std::uint32_t prod_value = station_kind == cat::Station::arrows       ? 16u
                                       : station_kind == cat::Station::enchanting ? 18u
                                       : station_kind == cat::Station::forge      ? 10u
                                       : station_kind == cat::Station::cauldron   ? 19u
                                       : station_kind == cat::Station::saw        ? 17u
                                       : station_kind == cat::Station::stove      ? 14u
                                       : station_kind == cat::Station::leather    ? 12u
                                       : at_grind                                 ? 11u
                                       : at_anvil                                 ? 1u
                                                                                  : 4u;
      image.put(DatImage::symbol_addr(prod_sym) + 0x18, prod_value);
      image.put(mob + 0x1f4, 1);
      image.put(mob + 0x1f8, 1);
      image.put(mob + 0x1fc, 1);
      image.put(mob + 0x200, 0);
      image.block(mob_pos_node, 8);
      image.block(mob_pos, 0x48);
      image.put(mob + 0x18c, mob_pos_node);
      image.put(mob_pos_node, mob_pos);
      image.put(mob_pos + 0x44, hero);
      if (at_grind) {
        put_zstring(mob + 0x1e0, 0x01041000, "SMITHSHARP");
        put_zstring(mob + 0x1b8, 0x01041100, "BSSHARP");
        put_zstring(mob + 0x1a4, 0x01041200, "");
        put_zstring(mob + 0x1cc, 0x01041300, "");
        image.put(DatImage::symbol_addr(ubc::grind_recipe::talent_symbol) + 0x18, 1u);
        image.put(DatImage::symbol_addr(10502u) + 0x18, 1u); // FIRSTVALUESHARP != 0
        image.put(DatImage::symbol_addr(ubc::grind_recipe::skill_symbol) + 0x18, 0u);
      } else if (station_kind == cat::Station::arrows || station_kind == cat::Station::enchanting) {
        const bool arrow = station_kind == cat::Station::arrows;
        put_zstring(mob + 0x1e0, 0x01041000, arrow ? "MAKEBOWS" : "ENCHANTING");
        put_zstring(mob + 0x1b8, 0x01041100, arrow ? "BOWSDW" : "ENCHANT");
        put_zstring(mob + 0x1a4, 0x01041200, "");
        put_zstring(mob + 0x1cc, 0x01041300, arrow ? "" : "B_USEENCHANTTABLE");
      } else if (station_kind == cat::Station::forge) {
        put_zstring(mob + 0x1e0, 0x01041000, "ORESMELTING");
        put_zstring(mob + 0x1b8, 0x01041100, "BSFIRE");
        put_zstring(mob + 0x1a4, 0x01041200, "");
        put_zstring(mob + 0x1cc, 0x01041300, "");
      } else if (station_kind == cat::Station::saw) {
        put_zstring(mob + 0x1e0, 0x01041000, "WOODSAW");
        put_zstring(mob + 0x1b8, 0x01041100, "BAUMSAEGE");
        put_zstring(mob + 0x1a4, 0x01041200, "ITMI_SAW");
        put_zstring(mob + 0x1cc, 0x01041300, "");
      } else if (station_kind == cat::Station::stove) {
        put_zstring(mob + 0x1e0, 0x01041000, "FRYINGMEAT");
        put_zstring(mob + 0x1b8, 0x01041100, "STOVE");
        put_zstring(mob + 0x1a4, 0x01041200, "");
        put_zstring(mob + 0x1cc, 0x01041300, "B_USESTOVE");
      } else if (station_kind == cat::Station::leather) {
        put_zstring(mob + 0x1e0, 0x01041000, "LEATHERWORK");
        put_zstring(mob + 0x1b8, 0x01041100, "LEATHERWORK");
        put_zstring(mob + 0x1a4, 0x01041200, "");
        put_zstring(mob + 0x1cc, 0x01041300, "B_USELWBENCH");
      } else if (station_kind == cat::Station::cauldron) {
        put_zstring(mob + 0x1e0, 0x01041000, "COOKING");
        put_zstring(mob + 0x1b8, 0x01041100, "CAULDRON");
        put_zstring(mob + 0x1a4, 0x01041200, "ITMI_SCOOP");
        put_zstring(mob + 0x1cc, 0x01041300, "");
      } else if (at_anvil) {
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
    host.dat = dat;
    host.hero = hero;
    host.next_pack_addr = 0x01600000;
    host.next_unpack_node = 0x01180000;
    host.next_unpack_item = 0x01280000;
    host.insert_at_head = true;
    host.use_real_edition_capture = edition;
    host.category_calls = 0;
    host.balance_fault = BalanceFault::none;
    host.on_copy = nullptr;
    host.calls.clear();
    host.events.clear();
    InterlockedExchange(&ubc_native::installed, 1);
    InterlockedExchange(&ubc_native::engine_thread, static_cast<LONG>(GetCurrentThreadId()));
    ubc_native::frame_depth = 1;
    ubc_native::update_depth = ubc_native::info_depth = ubc_native::choice_depth = 0;
    ubc_native::station_depth = ubc_native::collection_depth = ubc_native::resolved_read_depth = 0;
    ubc_native::cool_destroy_depth = 0;
    ubc_native::dndr_active = dndr;
    ubc_native::edition_active = edition;
    ubc_native::execution_enabled = true;
    ubc_native::disabled = false;
    ubc_native::frame = 100;
    ubc_native::generation = 1;
    ubc_native::end_compatibility_attempted = false;
    ubc_native::grind_initialized = false;
    ubc_native::grind_item_reader.reset();
    ubc_native::grind_preview_reader.reset();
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

void test_dndr_anvil_dialog_target(const Files& files) {
  namespace anvil = ubc::dndr::anvil;
  namespace abi = ubc::station_abi;
  namespace slots = ubc::station_recipe_snapshot_detail;
  using Result = ubc::InventoryPreparation;
  const auto kind = ubc::crafting_catalog::Station::anvil;
  WorldFixture wf(files, true, ModuleConfig{}, true, kind);
  const auto stack_flags = ubc::mixed_hotsteel::item_multi | 1u;
  // Gothic has already unpacked the ten hot steels and put one in the left hand.
  const std::string other_pack = "ITMISWORDRAW:10,ITMI_NUGGET:10";
  wf.set_inventory({{anvil::hot, 9, 1, stack_flags}}, other_pack);
  const auto hands = bind_dialog_hands(wf, true, kind);
  wf.activate();
  slots::HandWorkspace original_hands;
  CHECK(slots::begin_hands(ubc_native::live_memory, wf.hero, original_hands) ==
                ubc::StationHandReadIssue::none &&
            original_hands.before.hands.left.symbol == anvil::hot &&
            original_hands.before.hands.right.symbol == anvil::hammer,
        "the anvil holds the hot steel on the left and the hammer on the right");
  const auto prepare = [&](const ubc_native::Context& c) {
    host.hands = hands;
    host.snapshot = make_snapshot(c, 0x15001u, hands); // Learned sword.
    return ubc_native::prepare_ingredient_inventory(c, host.snapshot);
  };
  for (const int target : {1, 0, 1}) {
    wf.image.put(wf.mob + abi::mob_target_state, target);
    const auto c = ubc_native::context();
    std::printf("DNdR anvil target=%d owned=%d open=%d waiting=%d valid=%d\n", target,
                c.ownership_known, c.dialog.open, c.dialog.waiting, c.valid);
    CHECK(c.dialog_ready() && c.ownership_known && c.kind == kind,
          "the bound sword dialog stays ready across target 1, 0 and 1");
    if (target == 0) {
      CHECK(prepare(c) == Result::untouched && host.calls.empty() && wf.listed_amount(0) == 9 &&
                wf.current_pack() == other_pack &&
                slots::verify_hands(ubc_native::live_memory, original_hands),
            "target zero after Gothic's pure unpack needs no second unpack");
    }
  }

  wf.image.put(wf.mob + abi::mob_target_state, 0);
  const std::string pure_pack = other_pack + ",ITMISWORDRAWHOT:9";
  wf.set_inventory({}, pure_pack);
  wf.activate();
  CHECK(prepare(ubc_native::context()) == Result::untouched && host.calls.empty() &&
            wf.current_pack() == pure_pack,
        "pure packed hot steel needs no mixed-stack merge at target zero");

  wf.set_inventory({{anvil::hot, 1, 1, stack_flags}}, other_pack + ",ITMISWORDRAWHOT:8");
  wf.activate();
  const auto bound = ubc_native::context();
  CHECK(prepare(bound) == Result::prepared && host.calls.size() == 1 && wf.listed_amount(0) == 9 &&
            wf.current_pack() == other_pack &&
            slots::verify_hands(ubc_native::live_memory, original_hands),
        "target zero merges the mixed hot steel exactly once beside the reserved steel");

  wf.image.put(abi::information_manager + 0x40, 0);
  const auto busy = ubc_native::context();
  CHECK(busy.dialog.open && !busy.dialog_ready(), "a busy original dialog cannot open the menu");
  wf.image.put(abi::information_manager + 0x40, 1);
  wf.image.put(wf.dialog_view + ubc::selection_abi::view_opened, 0);
  wf.image.put(wf.dialog_view + ubc::selection_abi::view_closed, 1);
  wf.image.put(wf.dialog_view + ubc::selection_abi::view_active, 0);
  const auto hidden = ubc_native::context();
  CHECK(ubc_native::same_context(bound, hidden) && hidden.dialog.hidden && !hidden.dialog_ready(),
        "hiding the original dialog for the overlay keeps the bound anvil context");
  wf.image.put(wf.mob + abi::mob_target_state, 2);
  CHECK(!ubc_native::context().valid, "target outside a single-state station is invalid");
  wf.image.put(wf.mob + abi::mob_target_state, 0);
  wf.image.put(wf.mob_pos + abi::interaction_position_npc, 0);
  CHECK(!ubc_native::context().valid, "an anvil that no longer owns the hero is invalid");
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

  // Active-marker ('E') parity on Marcello and DNdR: packed target with 'E' is rejected
  // preflight (matching 0.0.86 via canonical_pack_token), while foreign RING:1E is allowed.
  {
    const ModuleConfig plain_dndr{ModState::absent, ModState::absent, ModState::verified};
    const ModuleConfig full_lhiver{ModState::verified, ModState::verified, ModState::verified, true,
                                   true};
    const auto r_dndr_active = run_dialog_unpack(files, true, plain_dndr, cat::Station::anvil,
                                                 dndr_anv, dndr_anv_inv, "ITMISWORDRAWHOT:3E");
    CHECK(r_dndr_active == Result::original && host.calls.empty() &&
              has_event("anvil_unpack_rejected",
                        static_cast<int>(ubc::ingredient_unpack::Issue::representation)),
          "DNdR anvil rejects packed active-marker stack preflight");
    const auto r_dndr_foreign =
        run_dialog_unpack(files, true, plain_dndr, cat::Station::anvil, dndr_anv, dndr_anv_inv,
                          "RING:1E,ITMISWORDRAWHOT:3");
    CHECK(r_dndr_foreign == Result::prepared && host.calls.size() == 1u,
          "DNdR anvil unpacks target alongside foreign active-marker entry");

    const auto r_lh_active = run_dialog_unpack(files, false, full_lhiver, cat::Station::anvil,
                                               lh_anv, lh_anv_inv, "ITMISWORDRAWHOT:3E");
    CHECK(r_lh_active == Result::original && host.calls.empty() &&
              has_event("anvil_unpack_rejected",
                        static_cast<int>(ubc::ingredient_unpack::Issue::representation)),
          "L'Hiver anvil rejects packed active-marker stack preflight");
    const auto r_lh_foreign = run_dialog_unpack(files, false, full_lhiver, cat::Station::anvil,
                                                lh_anv, lh_anv_inv, "RING:1E,ITMISWORDRAWHOT:3");
    CHECK(r_lh_foreign == Result::prepared && host.calls.size() == 1u,
          "L'Hiver anvil unpacks target alongside foreign active-marker entry");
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
        // Repeated attempt before result_guard lock sees visit lock directly.
        const auto visit_locked = ubc_native::prepare_ingredient_inventory(c, host.snapshot);
        CHECK(visit_locked == Result::uncertain && host.calls.size() == 1,
              "locked visit refuses further unpack calls before save load");
        ubc_native::result_guard.fail(ubc::CraftingResultIssue::inventory_unpack);
        CHECK(ubc_native::result_guard.unpack_locked() &&
                  !ubc_native::result_guard.permits_next() &&
                  ubc_native::result_guard.issue() == ubc::CraftingResultIssue::inventory_unpack,
              "Result::uncertain locks batch crafting until save load");
        // Repeated attempt after result_guard lock stops at grind_frame_capture_quiet with 0 calls.
        const auto guard_locked = ubc_native::prepare_ingredient_inventory(c, host.snapshot);
        CHECK(guard_locked == Result::original && host.calls.size() == 1,
              "result_guard unpack lock blocks further unpack calls before save load");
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

// Goal 3: MEM_PRIVATE executable trampoline passes through real plugin path and logs once.
void test_idle_module_poll(const Files& files) {
  WorldFixture wf(files, true, {}, true, ubc::crafting_catalog::Station::alchemy);
  wf.activate();
  host.missing_lookups = 0;
  ubc_native::initialize_end_compatibility(true);
  for (unsigned frame = 0; frame < 100; ++frame)
    ubc_native::initialize_end_compatibility(true);
  CHECK(host.missing_lookups == 1, "idle frames reuse missing zBugFixes result");
  ubc_native::end_compatibility();
  CHECK(host.missing_lookups == 2, "order recheck bypasses idle interval");
  ubc_native::observe_renderer_module();
  ubc_native::observe_renderer_module();
  CHECK(count_events("module_tested", R"("module":"g2a_avx2.dll")") == 1,
        "tested renderer reports its status once");
}

void test_private_trampoline_route(const Files& files) {
  namespace cat = ubc::crafting_catalog;
  using Result = ubc::InventoryPreparation;
  const ModuleConfig plain{ModState::absent, ModState::absent, ModState::verified};
  const std::vector<WorldFixture::ListedItem> dndr_alc_inv{
      {7007, 2, 32, ubc::mixed_hotsteel::item_multi | 32},
      {123, 3, 1, ubc::mixed_hotsteel::item_multi | 1}};
  constexpr std::uint32_t priv_tramp = 0x05200000;
  WorldFixture wf(files, true, plain, true, cat::Station::alchemy);
  wf.set_inventory(dndr_alc_inv, "RING:1E,ITPL_HEALTH_HERB_01:4,QUEST:1");
  const auto hands = bind_dialog_hands(wf, true, cat::Station::alchemy);
  wf.image.block(priv_tramp, 0x1000);
  host.set_private_trampoline(priv_tramp, 0x1000, PAGE_EXECUTE_READ);
  wf.image.patch_call(0x70f860 + 0x2c, priv_tramp + 0x40);
  wf.image.patch_jmp(0x7800c0, priv_tramp + 0x80);
  wf.activate();
  const auto c = ubc_native::context();
  host.hands = hands;
  host.snapshot = make_snapshot(c, 0x10001u, hands);
  const auto res = ubc_native::prepare_ingredient_inventory(c, host.snapshot);
  CHECK(res == Result::prepared && host.calls.size() == 1 && wf.listed_amount(0) == 6,
        "MEM_PRIVATE executable trampoline passes ingredient unpack");
  CHECK(count_events("foreign_trampoline", R"("address":"0x05200040","protect":"0x20")") == 1 &&
            count_events("foreign_trampoline") == 1,
        "MEM_PRIVATE trampoline logs foreign_trampoline once with address and protection");
}

// Goal 7: unpack_grind_inventory with unknown module versions + balance-mismatch -> lock path.
void test_grind_unpack_unknown_and_lock(const Files& files) {
  namespace cat = ubc::crafting_catalog;
  using Result = ubc::InventoryPreparation;
  // Recipe 0 at grindstone: ITMW_SCHWERT1 (symbol 16483) exclusively packed -> must unpack.
  const std::vector<WorldFixture::ListedItem> base_listed{
      {16613, 2, 1, ubc::mixed_hotsteel::item_multi | 1}};

  auto run_grind_case = [&](const ModuleConfig& cfg, std::uint32_t put_target,
                            bool use_private_tramp, BalanceFault fault,
                            const char* label) -> Result {
    WorldFixture wf(files, false, cfg, true, cat::Station::grind);
    wf.image.put(wf.mob + ubc::station_abi::mob_target_state, 0);
    wf.set_inventory(base_listed, "ITMW_SCHWERT1:3");
    if (use_private_tramp) {
      wf.image.block(put_target & ~0xfffu, 0x1000);
      host.set_private_trampoline(put_target & ~0xfffu, 0x1000, PAGE_EXECUTE_READWRITE);
    }
    if (put_target)
      wf.image.patch_call(ubc::grind_inventory_entry::put_call, put_target);
    wf.activate();
    const auto c = ubc_native::context();
    CHECK(c.valid && c.kind == cat::Station::grind,
          (std::string("grind context valid: ") + label).c_str());
    ubc_native::initialize_grind(c);
    host.balance_fault = fault;
    return ubc_native::unpack_grind_inventory(c);
  };

  // 1. Unknown ZBUGFIXES.DLL (unknown size + new RVA at 0x710e74) + unknown shw32.dll -> PASS.
  {
    const ModuleConfig unknown_grind{
        ModState::unknown_size, ModState::absent,  ModState::unknown_hash, false, false,
        ModState::unknown_hash, ModState::verified};
    const auto res = run_grind_case(unknown_grind, WorldFixture::zbug_base + 0x14500u, false,
                                    BalanceFault::none, "unknown zBugFixes+shw32+renderer");
    CHECK(res == Result::prepared && host.category_calls == 1 &&
              has_event("grind_inventory_unpacked") && count_events("module_untested") == 3,
          "unpack_grind_inventory passes with unknown ZBUGFIXES/shw32/g2a_avx2 and new RVA");
  }

  // 2. MEM_PRIVATE trampoline at 0x710e74 -> PASS + foreign_trampoline logged once.
  {
    const ModuleConfig plain{ModState::absent, ModState::absent, ModState::verified};
    const auto res = run_grind_case(plain, 0x05300020u, true, BalanceFault::none,
                                    "MEM_PRIVATE trampoline at 0x710e74");
    CHECK(res == Result::prepared && host.category_calls == 1 &&
              count_events("foreign_trampoline", R"("address":"0x05300020","protect":"0x40")") == 1,
          "unpack_grind_inventory accepts MEM_PRIVATE trampoline and logs foreign_trampoline");
  }

  // 3. Non-executable target at 0x710e74 -> REJECT (Result::original, 0 calls).
  {
    const ModuleConfig unknown_zbug{ModState::unknown_hash, ModState::absent, ModState::verified};
    const auto res = run_grind_case(unknown_zbug, 0x01900000u, false, BalanceFault::none,
                                    "non-executable target at 0x710e74");
    CHECK(res == Result::original && host.category_calls == 0 &&
              has_event("grind_unpack_rejected", static_cast<int>(Result::original)),
          "unpack_grind_inventory rejects non-executable 0x710e74 target without calling");
  }

  // 4. Balance mismatch -> Result::uncertain -> lock until save load at the grindstone.
  for (const auto fault :
       {BalanceFault::short_merge, BalanceFault::corrupt_other, BalanceFault::leftover_token}) {
    const ModuleConfig unknown_zbug{ModState::unknown_size, ModState::absent, ModState::verified};
    WorldFixture wf(files, false, unknown_zbug, true, cat::Station::grind);
    wf.set_inventory(base_listed, "ITMW_SCHWERT1:3");
    wf.image.patch_call(ubc::grind_inventory_entry::put_call, WorldFixture::zbug_base + 0x14500u);
    wf.activate();
    const auto c = ubc_native::context();
    ubc_native::initialize_grind(c);
    host.balance_fault = fault;
    const auto first = ubc_native::unpack_grind_inventory(c);
    CHECK(first == Result::uncertain && host.category_calls == 1 &&
              has_event("grind_unpack_rejected", static_cast<int>(Result::uncertain)),
          "grindstone balance mismatch yields Result::uncertain");
    // The production unpack path must raise the persistent lock itself.
    CHECK(ubc_native::result_guard.unpack_locked() && !ubc_native::result_guard.permits_next() &&
              !ubc_native::grind_frame_capture_quiet(),
          "grindstone Result::uncertain locks crafting and blocks quiet frame capture");
    // Retry while locked must return original without calling unpack again.
    wf.set_inventory(base_listed, "ITMW_SCHWERT1:3");
    const auto locked_retry = ubc_native::unpack_grind_inventory(c);
    CHECK(locked_retry == Result::original && host.category_calls == 1,
          "locked grindstone refuses further unpack calls before save load");
    // Save load clears the lock and a clean unpack succeeds again.
    ubc_native::result_guard.inventory_loaded();
    CHECK(!ubc_native::result_guard.unpack_locked() && ubc_native::result_guard.permits_next() &&
              ubc_native::grind_frame_capture_quiet(),
          "save load clears grindstone unpack lock");
    host.balance_fault = BalanceFault::none;
    wf.set_inventory(base_listed, "ITMW_SCHWERT1:3");
    const auto recovered = ubc_native::unpack_grind_inventory(c);
    CHECK(recovered == Result::prepared && host.category_calls == 2 && wf.current_pack().empty(),
          "grindstone unpack succeeds again after save load");
  }
}

// Goal 7: dndr_forge::profile_issue (forge_profile_issue) with unknown versions & MEM_PRIVATE.
void test_dndr_forge_profile_issue_unknown(const Files& files) {
  namespace cat = ubc::crafting_catalog;
  constexpr std::uint32_t end_tramp = 0x64202000u;
  constexpr std::uint32_t forge_stub = 0x64203000u;
  constexpr std::uint32_t input_device = 0x01060000u;

  auto prepare_forge_world = [&](WorldFixture& wf) {
    // Valid oCMobInter vtable for both dndr_forge and station_end_contract.
    wf.image.put(WorldFixture::mob, 0x83c914u);
    // Install own end hook at 0x721950 + trampoline at end_tramp.
    wf.image.block(end_tramp, 16);
    std::memcpy(wf.image.at(end_tramp, 6), wf.image.at(0x721950u, 6), 6);
    wf.image.patch_jmp(end_tramp + 6u, 0x721956u);
    wf.image.patch_jmp(0x721950u, static_cast<std::uint32_t>(
                                      reinterpret_cast<std::uintptr_t>(&ubc_native::observe_end)));
    wf.image.at(0x721955u, 1)[0] = 0x90;
    host.end_hook_trampoline = end_tramp;
    // Union DNdR forge item patch: 8x NOP at 0x720d85 + JMP at 0x75479b to stub.
    std::memset(wf.image.at(0x720d85u, 8), 0x90, 8);
    wf.image.block(forge_stub, 20);
    host.load_module(L"FOREIGN_PLUGIN.DLL", forge_stub - 0x3000u, 0x5000u, {});
    const std::array<std::uint8_t, 7> reset{{0xc7, 0x43, 0x18, 0, 0, 0, 0}};
    std::memcpy(wf.image.at(forge_stub, 7), reset.data(), reset.size());
    wf.image.patch_call(forge_stub + 7u, 0x74a340u);
    wf.image.patch_jmp(forge_stub + 12u, 0x7547a0u);
    wf.image.patch_jmp(0x75479bu, forge_stub);
    // Bind Gothic input device vtable (0x830b64 already inside Gothic2.exe).
    wf.image.block(input_device, 0x20);
    wf.image.put(input_device, 0x830b64u);
    wf.image.ensure_put(ubc_native::m::input_pointer, input_device);
  };

  const ModuleConfig plain_forge{ModState::absent, ModState::absent, ModState::verified};
  for (const bool executable : {false, true}) {
    WorldFixture wf(files, true, plain_forge, false, cat::Station::forge);
    prepare_forge_world(wf);
    host.set_private_trampoline(forge_stub, 20, executable ? PAGE_EXECUTE_READ : PAGE_READWRITE);
    if (executable)
      wf.image.patch_jmp(0x749350u, forge_stub);
    wf.activate();
    const auto* issue = ubc_native::forge_profile_issue(WorldFixture::mob);
    CHECK(executable ? !issue : issue && !std::strcmp(issue, "forge_item_patch_rejected"),
          "forge checks stub execution permission and accepts executable PutInInv entry hooks");
  }
  for (const auto* profile : {&ubc_native::f::smithy, &ubc_native::f::pan, &ubc_native::f::stove}) {
    WorldFixture wf(files, true, plain_forge, false, cat::Station::forge);
    wf.set_inventory({{profile->items[0].symbol, 2, 1, ubc::mixed_hotsteel::item_multi | 1}}, "");
    wf.activate();
    ubc_native::station = profile;
    ubc_native::hero = WorldFixture::hero;
    ubc_native::order = {};
    auto stock = ubc_native::sample();
    CHECK(ubc_native::order.open(stock, 1, profile->kind) && ubc_native::order.start(stock),
          "animation order starts with verified stock");
    CHECK(!ubc_native::witness(ubc_native::f::Witness::reservation) &&
              ubc_native::result_guard.unpack_locked() && !ubc_native::result_guard.permits_next(),
          "rejected native animation balance locks further orders until load");
    ubc_native::result_guard.inventory_loaded();
    CHECK(ubc_native::result_guard.permits_next(), "loading clears animation inventory lock");
  }

  for (const bool transition : {false, true})
    for (const bool recovers : {true, false}) {
      WorldFixture wf(files, true, plain_forge, false, cat::Station::forge);
      wf.set_inventory({{ubc_native::f::cold, 2, 1, ubc::mixed_hotsteel::item_multi}}, "OTHER:1");
      wf.activate();
      ubc_native::station = &ubc_native::f::smithy;
      ubc_native::hero = WorldFixture::hero;
      ubc_native::world = WorldFixture::world;
      ubc_native::Context c;
      c.hero = ubc_native::hero;
      c.world = ubc_native::world;
      c.identity_known = true;
      ubc_native::order = {};
      auto stock = ubc_native::sample();
      CHECK(ubc_native::order.open(stock, 1) && ubc_native::order.start(stock),
            "animation balance retry starts with known material");
      wf.image.put(WorldFixture::hero + 0x724, 0xffff0000u);
      CHECK(!ubc_native::witness(ubc_native::f::Witness::reservation) &&
                ubc_native::retry_forge_balance(c) && !ubc_native::result_guard.unpack_locked(),
            "unreadable witness pauses the batch without locking after one sample");
      if (transition) {
        // The material left storage; the handoff and product have not appeared yet.
        wf.set_inventory({{ubc_native::f::cold, 1, 1, ubc::mixed_hotsteel::item_multi}}, "OTHER:1");
        const auto interim = ubc_native::sample();
        CHECK(interim.unambiguous && !ubc_native::order.remaining_piece_matches(
                                         ubc_native::f::Witness::reservation, interim),
              "intermediate stock is readable and not yet the expected result");
      }
      ++ubc_native::frame;
      CHECK(ubc_native::retry_forge_balance(c) && ubc_native::retry_forge_balance(c) &&
                !ubc_native::result_guard.unpack_locked(),
            "a transitional or unreadable sample gets the remaining frame");
      if (recovers)
        wf.set_inventory({{ubc_native::f::cold, 1, 1, ubc::mixed_hotsteel::item_multi},
                          {ubc_native::f::hot, 1, 1, ubc::mixed_hotsteel::item_multi}},
                         "OTHER:2");
      ++ubc_native::frame;
      CHECK(
          !ubc_native::retry_forge_balance(c) &&
              ubc_native::result_guard.unpack_locked() != recovers,
          "completed piece recovers; a persistent missing or mismatched balance locks until load");
      ubc_native::result_guard.inventory_loaded();
    }
  // 1. Unknown ZBUGFIXES.DLL (new size) + unknown shw32.dll (new hash), all 3 storage calls patched.
  {
    const ModuleConfig unknown_forge{
        ModState::unknown_size, ModState::absent,  ModState::verified, false, false,
        ModState::unknown_hash, ModState::verified};
    WorldFixture wf(files, true, unknown_forge, false, cat::Station::forge);
    prepare_forge_world(wf);
    wf.image.patch_call(0x721e53u, WorldFixture::zbug_base + 0x13100u);
    wf.image.patch_call(0x754805u, WorldFixture::zbug_base + 0x13200u);
    wf.image.patch_call(0x74adb6u, WorldFixture::zbug_base + 0x13300u);
    wf.activate();
    const char* issue = ubc_native::forge_profile_issue(WorldFixture::mob);
    CHECK(
        issue == nullptr && count_events("module_untested") == 2,
        "dndr_forge::profile_issue passes with unknown ZBUGFIXES/shw32 and patched storage calls");
  }

  // 2. MEM_PRIVATE trampoline on all 3 storage calls -> PASS + foreign_trampoline logged once.
  {
    const ModuleConfig plain{ModState::absent, ModState::absent, ModState::verified};
    WorldFixture wf(files, true, plain, false, cat::Station::forge);
    prepare_forge_world(wf);
    constexpr std::uint32_t priv = 0x05400000u;
    wf.image.block(priv, 0x1000);
    host.set_private_trampoline(priv, 0x1000, PAGE_EXECUTE_READ);
    wf.image.patch_call(0x721e53u, priv + 0x10u);
    wf.image.patch_call(0x754805u, priv + 0x20u);
    wf.image.patch_call(0x74adb6u, priv + 0x30u);
    wf.activate();
    const char* issue = ubc_native::forge_profile_issue(WorldFixture::mob);
    CHECK(issue == nullptr &&
              count_events("foreign_trampoline", R"("address":"0x05400010","protect":"0x20")") == 1,
          "dndr_forge::profile_issue accepts MEM_PRIVATE trampoline and logs once");
  }

  // 3. Non-executable target on 0x754805 -> "forge_storage_path_rejected".
  {
    const ModuleConfig unknown_zbug{ModState::unknown_hash, ModState::absent, ModState::verified};
    WorldFixture wf(files, true, unknown_zbug, false, cat::Station::forge);
    prepare_forge_world(wf);
    wf.image.patch_call(0x721e53u, WorldFixture::zbug_base + 0x13100u);
    wf.image.patch_call(0x754805u, 0x01900000u);
    wf.activate();
    const char* issue = ubc_native::forge_profile_issue(WorldFixture::mob);
    CHECK(issue != nullptr && std::strcmp(issue, "forge_storage_path_rejected") == 0,
          "dndr_forge::profile_issue rejects non-executable storage call target");
  }

  // 4. Non-executable target on 0x721e53 -> "forge_end_path_rejected".
  {
    const ModuleConfig unknown_zbug{ModState::unknown_hash, ModState::absent, ModState::verified};
    WorldFixture wf(files, true, unknown_zbug, false, cat::Station::forge);
    prepare_forge_world(wf);
    wf.image.patch_call(0x721e53u, 0x01900000u);
    wf.activate();
    const char* issue = ubc_native::forge_profile_issue(WorldFixture::mob);
    CHECK(issue != nullptr && std::strcmp(issue, "forge_end_path_rejected") == 0,
          "dndr_forge::profile_issue rejects non-executable end-path storage target");
  }
}

// Goal 7: tobacco_module_checks with unknown versions, MEM_PRIVATE trampoline, and bad targets.
void test_tobacco_module_checks_unknown(const Files& files) {
  namespace cat = ubc::crafting_catalog;
  auto bind_tobacco_externals = [](WorldFixture& wf, std::uint32_t hasitems_entry = 0x6e72e0u) {
    wf.image.put(DatImage::symbol_addr(160) + 0x18, hasitems_entry);
    wf.image.put(DatImage::symbol_addr(170) + 0x18, 0x6e7b60u);
    wf.image.put(DatImage::symbol_addr(184) + 0x18, 0x6e8200u);
  };

  // 1. All 5 modules unknown (ZBUGFIXES, shw32, ZPE, msvcr100, UNION_VOB_LOCATOR),
  //    patched 0x6e73b0 + 0x83c758 -> PASS with executable call and slot targets.
  {
    const ModuleConfig unknown_all{
        ModState::unknown_size, ModState::unknown_size, ModState::verified, false, false,
        ModState::unknown_hash, ModState::unknown_hash};
    WorldFixture wf(files, false, unknown_all, true, cat::Station::alchemy);
    constexpr std::uint32_t loc_base = 0x6d000000u;
    constexpr std::uint32_t loc_size = 0x99000u;
    wf.image.block(loc_base, loc_size);
    ubc::lhiver::Digest loc_digest{};
    loc_digest[0] = 0xee;
    host.load_module(L"UNION_VOB_LOCATOR.DLL", loc_base, loc_size, loc_digest);
    bind_tobacco_externals(wf);
    const std::uint32_t hasitems_target = WorldFixture::zbug_base + 0x15200u;
    const std::uint32_t insert_target = loc_base + 0x24000u;
    wf.image.patch_call(0x6e73b0u, hasitems_target);
    wf.image.ensure_put(ubc::vob_inventory_insert_compat::slot_address, insert_target);
    wf.activate();
    ubc::bow_item_native::BowDispatch targets{};
    ubc::tobacco::Checks checks{};
    ubc_native::tobacco_module_checks(targets, checks);
    CHECK(checks.ok() && targets.unpack_target == hasitems_target &&
              targets.insert_target == insert_target && count_events("module_untested") == 5,
          "tobacco_module_checks passes with 5 unknown modules and new patched targets");
  }

  // 2. MEM_PRIVATE trampoline on 0x6e73b0 + 0x83c758 -> PASS + foreign_trampoline logged once.
  {
    const ModuleConfig plain{ModState::absent, ModState::absent, ModState::verified};
    WorldFixture wf(files, false, plain, true, cat::Station::alchemy);
    bind_tobacco_externals(wf);
    constexpr std::uint32_t priv = 0x05500000u;
    wf.image.block(priv, 0x1000);
    host.set_private_trampoline(priv, 0x1000, PAGE_EXECUTE_READWRITE);
    wf.image.patch_call(0x6e73b0u, priv + 0x30u);
    wf.image.ensure_put(ubc::vob_inventory_insert_compat::slot_address, priv + 0x50u);
    wf.activate();
    ubc::bow_item_native::BowDispatch targets{};
    ubc::tobacco::Checks checks{};
    ubc_native::tobacco_module_checks(targets, checks);
    CHECK(checks.ok() && targets.unpack_target == priv + 0x30u &&
              targets.insert_target == priv + 0x50u &&
              count_events("foreign_trampoline", R"("address":"0x05500030","protect":"0x40")") == 1,
          "tobacco_module_checks accepts MEM_PRIVATE trampoline and logs once");
  }

  // 3. Non-executable targets (0x6e73b0, 0x83c758, external symbol 160) -> REJECT.
  for (unsigned kind = 0; kind < 3; ++kind) {
    const ModuleConfig unknown_zbug{ModState::unknown_hash, ModState::absent, ModState::verified};
    WorldFixture wf(files, false, unknown_zbug, true, cat::Station::alchemy);
    bind_tobacco_externals(wf, kind == 2 ? 0x01900000u : 0x6e72e0u);
    if (kind == 0)
      wf.image.patch_call(0x6e73b0u, 0x01900000u);
    if (kind == 1)
      wf.image.ensure_put(ubc::vob_inventory_insert_compat::slot_address, 0x01900000u);
    wf.activate();
    ubc::bow_item_native::BowDispatch targets{};
    ubc::tobacco::Checks checks{};
    ubc_native::tobacco_module_checks(targets, checks);
    CHECK(!checks.ok(), "tobacco_module_checks rejects non-executable target");
  }
}

void test_edition_packed_and_mixed(const Files& files) {
  if (!files.edition_dat)
    return;
  namespace cat = ubc::crafting_catalog;
  using Result = ubc::InventoryPreparation;
  const ModuleConfig edition_cfg{ModState::verified, ModState::verified, ModState::verified, true,
                                 true};
  const auto find_row = [](const ubc::CraftingSnapshot& s,
                           cat::RecipeId id) -> const ubc::CraftingState* {
    for (const auto& row : s.recipes)
      if (row.evaluated && row.id == id)
        return &row;
    return nullptr;
  };
  const auto set_talent_array = [](WorldFixture& wf, std::uint32_t sym, std::uint32_t element,
                                   std::uint32_t value) {
    constexpr std::uint32_t array_addr = 0x01450000u;
    if (!wf.image.at(array_addr, 80))
      wf.image.block(array_addr, 80);
    wf.image.put(DatImage::symbol_addr(sym) + 0x18, array_addr);
    wf.image.put(array_addr + element * 4u, value);
  };

  for (const bool arrows : {false, true}) {
    WorldFixture wf(files, false, edition_cfg, true,
                    arrows ? cat::Station::arrows : cat::Station::enchanting, true);
    auto& rows = ubc_native::rows;
    rows = {};
    rows.valid = true;
    rows.generation = 1;
    rows.view = WorldFixture::dialog_view;
    const auto base = arrows ? 0u : 3u;
    for (unsigned i : {2u, 1u, 0u}) {
      const auto& owner = ubc::edition::workshop_owners[base + i];
      rows.rows[rows.count++] = {true,
                                 owner.npc,
                                 owner.number,
                                 0,
                                 static_cast<int>(owner.condition->symbol),
                                 static_cast<int>(owner.information->symbol),
                                 0,
                                 1,
                                 owner.instance};
    }
    wf.image.put(rows.view + ubc::selection_abi::view_count, 3u);
    wf.image.put(rows.view + ubc::selection_abi::view_selected, 0u);
    wf.image.put(DatImage::symbol_addr(arrows ? 12908 : 12026) + 0x18, 1u);
    constexpr auto multi = ubc::mixed_hotsteel::item_multi | 1u;
    if (arrows) {
      for (unsigned i = 0; i < 3; ++i)
        set_talent_array(wf, 1484, i, 1);
      wf.set_inventory({{8438, 16, 1, multi}, {7436, 11, 1, multi}, {8671, 25, 8, 0x280008u}}, "");
    } else {
      constexpr unsigned table = 0x01451000, mage = 0x01451100;
      wf.image.block(table, 128);
      wf.image.block(mage, 0x30);
      wf.image.put(WorldFixture::hero + 0x568, table);
      wf.image.put(WorldFixture::hero + 0x56c, 20u);
      wf.image.put(WorldFixture::hero + 0x570, 20u);
      wf.image.put(table + 28, mage);
      wf.image.put(mage + 0x24, 7u);
      wf.image.put(mage + 0x28, 1u);
      set_talent_array(wf, 1406, 0, 0);
      wf.set_inventory(
          {{8522, 4, 1, multi}, {8519, 3, 1, multi | 0x40000000u}, {8516, 2, 1, multi}}, "");
    }
    wf.activate();
    auto sample = [&] { return ubc_native::capture(ubc_native::context()).snapshot; };
    const auto first = sample();
    auto offered = [&](const auto& snap, unsigned i) {
      const auto* row = find_row(snap, ubc::edition::workshop_first + base + i);
      return row && row->material_verified && row->maximum;
    };
    CHECK(offered(first, 0) && offered(first, 1) == arrows && offered(first, 2),
          "reversed INFO order, invalid middle stack isolated");
    --rows.count;
    wf.image.put(rows.view + ubc::selection_abi::view_count, 2u);
    const auto missing = sample();
    CHECK(!offered(missing, 0) && offered(missing, 2), "missing INFO leaves other owner available");
    if (arrows) {
      wf.image.put(WorldFixture::item_addr(2) + 0x158, 0x80008u);
      CHECK(!ubc::edition_has_offer(sample()), "non-stackable product blocks the order");
    } else {
      wf.image.put(0x01451128, 0u);
      CHECK(!ubc_native::context().valid, "unlearned magic circle stays in original dialogue");
    }
    rows = {};
  }
  // 1. Edition Alchemy (purely packed after fresh load, AND mixed):
  //    Mana essence (0x20004), Green Novice (0x2400c with ITPL_TEMP_HERB), Honey tobacco (0x2b001).
  for (const bool mixed : {false, true}) {
    WorldFixture wf(files, false, edition_cfg, true, cat::Station::alchemy, true);
    set_talent_array(wf, 1445u, 3u, 1u);                   // Mana essence learned
    wf.image.put(DatImage::symbol_addr(3411u) + 0x18, 1u); // Green Novice learned
    wf.set_hand_item(0x01300000u, static_cast<std::int32_t>(ubc::edition::flask), true);
    if (mixed) {
      wf.set_inventory({{8571, 2, 32, ubc::mixed_hotsteel::item_multi | 32u},
                        {8434, 1, 1, ubc::mixed_hotsteel::item_multi | 1u},
                        {8599, 1, 32, ubc::mixed_hotsteel::item_multi | 0x1000u | 32u}},
                       "ITPL_MANA_HERB_01:10,ITMI_FLASK:4,ITPL_SWAMPHERB:4,ITPL_TEMP_HERB:1,"
                       "ITMI_APFELTABAK:6,ITFO_HONEY:5,ITPO_MANA_01:2,ITMI_HONIGTABAK:1,RING:1E");
    } else {
      wf.set_inventory({},
                       "ITPL_MANA_HERB_01:12,ITMI_FLASK:5,ITPL_SWAMPHERB:4,ITPL_TEMP_HERB:2,"
                       "ITMI_APFELTABAK:6,ITFO_HONEY:5,ITPO_MANA_01:2,ITMI_HONIGTABAK:1,RING:1E");
    }
    wf.activate();
    const auto c = ubc_native::context();
    CHECK(c.valid && c.kind == cat::Station::alchemy, "Edition alchemy context valid");
    const auto before = ubc_native::capture(c);
    CHECK(!ubc::edition_has_offer(before.snapshot),
          "Edition alchemy has no verified offer before unpacking packed/mixed items");
    const auto res = ubc_native::prepare_ingredient_inventory(c, before.snapshot);
    CHECK(res == Result::prepared && !host.calls.empty() && wf.current_pack() == "RING:1E",
          "Edition alchemy unpacks all packed and mixed ingredients and outputs");
    const auto after = ubc_native::capture(c);
    CHECK(ubc::edition_has_offer(after.snapshot),
          "Edition alchemy exposes verified offer after unpacking");
    const auto* mana = find_row(after.snapshot, 0x20004);
    const auto* novice = find_row(after.snapshot, 0x2400c);
    const auto* honey = find_row(after.snapshot, 0x2b001);
    CHECK(mana && mana->material_verified && mana->maximum == 6,
          "Edition Mana essence reaches full maximum 6 after unpacking");
    CHECK(novice && novice->material_verified && novice->maximum == 2,
          "Edition Green Novice with ITPL_TEMP_HERB reaches maximum 2 after unpacking");
    CHECK(honey && honey->material_verified && honey->maximum == 5,
          "Edition Honey tobacco reaches maximum 5 after unpacking");
    ubc::CraftingSession menu;
    CHECK(menu.open(after.snapshot, 0x20004) && menu.maximum() == 6,
          "Edition alchemy quantity menu opens with maximum 6");
  }

  // 2. Edition workshops (including both smelting submenus): both purely packed and mixed.
  struct WorkCase {
    cat::Station station;
    cat::RecipeId id;
    std::int32_t input_sym;
    std::uint32_t input_cat;
    const char* packed_only;
    std::vector<WorldFixture::ListedItem> mixed_listed;
    const char* mixed_packed;
    std::uint32_t expected_max;
    std::int32_t hand_sym;
    int right_tmp_level;
    std::uint32_t knowledge_sym;
  };
  const std::vector<WorkCase> cases{
      {cat::Station::saw,
       0x21001,
       8439,
       1,
       "ITMI_WOODBAR_BIG:4,ITMI_WOODBAR:2,RING:1E",
       {{8439, 1, 1, ubc::mixed_hotsteel::item_multi | 1u}},
       "ITMI_WOODBAR_BIG:3,ITMI_WOODBAR:2,RING:1E",
       4,
       8442,
       0,
       0},
      {cat::Station::stove,
       0x21002,
       8010,
       32,
       "ITFOMUTTONRAW:5,ITFOMUTTON:2,RING:1E",
       {{8010, 2, 32, ubc::mixed_hotsteel::item_multi | 32u}},
       "ITFOMUTTONRAW:3,ITFOMUTTON:2,RING:1E",
       5,
       -1,
       0,
       0},
      {cat::Station::leather,
       0x21100,
       7764,
       1,
       "ITAT_SHEEPFUR:6,ITMI_LEATHER:3,RING:1E",
       {{7764, 2, 1, ubc::mixed_hotsteel::item_multi | 1u}},
       "ITAT_SHEEPFUR:4,ITMI_LEATHER:3,RING:1E",
       6,
       8469,
       1,
       ubc::edition::leather_talent},
      {cat::Station::cauldron,
       0x21003,
       8589,
       32,
       "ITPL_MUSHROOM_01:15,ITAT_MEATBUGFLESH:9,ITFO_WATER:3,ITFO_MEATBUGRAGOUT:1,RING:1E",
       {{8589, 5, 32, ubc::mixed_hotsteel::item_multi | 32u},
        {8037, 1, 32, ubc::mixed_hotsteel::item_multi | 32u}},
       "ITPL_MUSHROOM_01:10,ITAT_MEATBUGFLESH:9,ITFO_WATER:2,ITFO_MEATBUGRAGOUT:1,RING:1E",
       3,
       8440,
       0,
       ubc::edition::ragout_knowledge},
      {cat::Station::forge,
       0x21004,
       7435,
       1,
       "ITMI_IRONNUGGET_ADDON:9,ITMI_STEELBAR:2,RING:1E",
       {{7435, 2, 1, ubc::mixed_hotsteel::item_multi | 1u}},
       "ITMI_IRONNUGGET_ADDON:7,ITMI_STEELBAR:2,RING:1E",
       4,
       9102,
       1,
       13038},
      {cat::Station::forge,
       0x21005,
       7435,
       1,
       "ITMI_IRONNUGGET_ADDON:9,ITMI_NUGGET:3,ITMI_MAGICBAR:2,RING:1E",
       {{7435, 2, 1, ubc::mixed_hotsteel::item_multi | 1u}},
       "ITMI_IRONNUGGET_ADDON:7,ITMI_NUGGET:3,ITMI_MAGICBAR:2,RING:1E",
       3,
       9102,
       1,
       13039},
  };
  for (const auto* prop : {"ITMI_PLIERS_SMLT", "ITMI_PLIERS_SMLT_2"}) {
    WorldFixture wf(files, false, edition_cfg, true, cat::Station::forge, true);
    wf.image.put(DatImage::symbol_addr(13038) + 0x18, 1u);
    wf.set_hand_item(0x01301000u, 9101, false);
    wf.set_hand_item(0x01300000u, 9102, true);
    wf.image.put(WorldFixture::left_slot + 0x18, 1u);
    wf.image.put(WorldFixture::right_slot + 0x18, 1u);
    const auto pack = std::string("ITMI_IRONNUGGET_ADDON:8,") + prop + ":1";
    wf.set_inventory({}, pack.c_str());
    wf.activate();
    const auto c = ubc_native::context();
    const auto before = ubc_native::capture(c);
    CHECK(c.valid && !ubc::edition_has_offer(before.snapshot), "stored pliers block smelting");
    ubc_native::prepare_ingredient_inventory(c, before.snapshot);
    CHECK(host.calls.empty() && wf.current_pack() == pack, "stored pliers also block unpacking");
  }
  for (const auto& wc : cases) {
    for (const bool mixed : {false, true}) {
      WorldFixture wf(files, false, edition_cfg, true, wc.station, true);
      if (wc.station == cat::Station::forge) {
        wf.set_hand_item(0x01301000u, 9101, false);
        wf.image.put(WorldFixture::left_slot + 0x18, 1u);
      }
      if (wc.knowledge_sym)
        wf.image.put(DatImage::symbol_addr(wc.knowledge_sym) + 0x18, 1u);
      if (wc.hand_sym >= 0) {
        wf.set_hand_item(0x01300000u, wc.hand_sym, true);
        if (wc.right_tmp_level)
          wf.image.put(WorldFixture::right_slot + 0x18,
                       static_cast<std::uint32_t>(wc.right_tmp_level));
      }
      if (mixed)
        wf.set_inventory(wc.mixed_listed, wc.mixed_packed);
      else
        wf.set_inventory({}, wc.packed_only);
      wf.activate();
      const auto c = ubc_native::context();
      CHECK(c.valid && c.kind == wc.station, "Edition workshop context valid");
      if (wc.station == cat::Station::forge) {
        CHECK(c.smelting == cat::find(wc.id)->work->owner, "original forge category");
        auto set = [&](unsigned symbol, unsigned value) {
          wf.image.put(DatImage::symbol_addr(symbol) + 0x18, value);
        };
        set(4066, 1);
        CHECK(!ubc_native::context().valid, "unfinished blade keeps original");
        set(4066, 0);
        set(wc.knowledge_sym, 0);
        CHECK(!ubc_native::context().valid, "forge root keeps original");
        set(wc.knowledge_sym, 1);
      }
      const auto before = ubc_native::capture(c);
      if (mixed)
        CHECK(!ubc::edition_has_offer(before.snapshot),
              "Edition workshop rejects mixed stock before unpack");
      const auto res = ubc_native::prepare_ingredient_inventory(c, before.snapshot);
      CHECK(res == Result::prepared && !host.calls.empty() && wf.current_pack() == "RING:1E",
            "Edition workshop unpacks packed/mixed materials");
      const auto after = ubc_native::capture(c);
      const auto* row = find_row(after.snapshot, wc.id);
      CHECK(ubc::edition_has_offer(after.snapshot) && row && row->material_verified &&
                row->maximum == wc.expected_max,
            "Edition workshop offers exact maximum after unpack");
      ubc::CraftingSession menu;
      CHECK(menu.open(after.snapshot, wc.id) && menu.maximum() == wc.expected_max,
            "Edition workshop quantity menu opens with exact maximum");
    }
  }

  // 3. Failed unpack fallback -> Result::original, zero engine calls, original dialog retained.
  {
    WorldFixture wf(files, false, edition_cfg, true, cat::Station::alchemy, true);
    set_talent_array(wf, 1445u, 3u, 1u);
    wf.set_hand_item(0x01300000u, static_cast<std::int32_t>(ubc::edition::flask), true);
    wf.set_inventory({}, "ITPL_MANA_HERB_01:12,ITMI_FLASK:5");
    wf.image.patch_call(0x70f860 + 0x2c, 0x01900000u); // non-executable target rejects preflight
    wf.activate();
    const auto c = ubc_native::context();
    const auto before = ubc_native::capture(c);
    const auto res = ubc_native::prepare_ingredient_inventory(c, before.snapshot);
    CHECK(res == Result::original && host.calls.empty() && !ubc::edition_has_offer(before.snapshot),
          "Edition alchemy failed unpack falls back cleanly to original dialog");
  }
  for (const bool mixed : {true, false}) {
    WorldFixture wf(files, false, edition_cfg, true, cat::Station::saw, true);
    wf.set_hand_item(0x01300000u, 8442, true);
    if (mixed)
      wf.set_inventory({{8439, 1, 1, ubc::mixed_hotsteel::item_multi | 1u}}, "ITMI_WOODBAR_BIG:3");
    else
      wf.set_inventory({}, "ITMI_WOODBAR_BIG:4");
    wf.image.patch_call(0x70f860 + 0x2c, 0x01900000u);
    wf.activate();
    const auto c = ubc_native::context();
    const auto before = ubc_native::capture(c);
    const auto res = ubc_native::prepare_ingredient_inventory(c, before.snapshot);
    CHECK(res == (mixed ? Result::original : Result::untouched) && host.calls.empty() &&
              ubc::edition_has_offer(before.snapshot) == !mixed,
          "Edition saw failed unpack falls back when mixed and preserves pure-packed offer");
  }

  // 4. verify_inserted negative cases on pure-pack Edition unpack: wrong position,
  //    duplicate node, and wrong amount must each fail with Result::uncertain, stay
  //    locked across leave (falling back to the original dialog), and unlock on reload.
  for (const auto fault :
       {BalanceFault::pure_wrong_pos, BalanceFault::pure_dup_node, BalanceFault::short_merge}) {
    WorldFixture wf(files, false, edition_cfg, true, cat::Station::saw, true);
    wf.set_hand_item(0x01300000u, 8442, true);
    wf.set_inventory({{8434, 2, 1, ubc::mixed_hotsteel::item_multi | 1u}},
                     "ITMI_WOODBAR_BIG:4,RING:1E");
    wf.activate();
    host.balance_fault = fault;
    const auto c = ubc_native::context();
    const auto before = ubc_native::capture(c);
    const auto res = ubc_native::prepare_ingredient_inventory(c, before.snapshot);
    CHECK(res == Result::uncertain && host.calls.size() == 1u &&
              has_event("ingredient_unpack_rejected",
                        static_cast<int>(ubc::ingredient_unpack::Issue::result)),
          "Edition pure-pack verify_inserted fault yields Result::uncertain");
    ubc_native::leave_ingredient_inventory();
    const auto retry = ubc_native::prepare_ingredient_inventory(c, before.snapshot);
    CHECK(retry == Result::uncertain && host.calls.size() == 1u,
          "Edition pure-pack verify_inserted fault stays locked until inventory reload");
    ubc_native::reset_ingredient_inventory();
  }
}
} // namespace unpack_host

int main(int argc, char** argv) {
  if ((argc != 10 && argc != 11) || std::strcmp(argv[1], "--local-files") != 0) {
    std::fprintf(stderr,
                 "Usage: %s --local-files EXE LHIVER_MOD ZBUG SHW32 CRT ZPE RENDERER DNDR_DAT "
                 "[EDITION_MOD]\n",
                 argv[0]);
    return 2;
  }
  const unpack_host::Files files(argv[2], argv[3], argv[4], argv[5], argv[6], argv[7], argv[8],
                                 argv[9], argc == 11 ? argv[10] : nullptr);
  unpack_host::test_dndr_anvil_dialog_target(files);
  unpack_host::test_befund_a_and_matrix(files);
  unpack_host::test_idle_module_poll(files);
  unpack_host::test_private_trampoline_route(files);
  unpack_host::test_grind_unpack_unknown_and_lock(files);
  unpack_host::test_dndr_forge_profile_issue_unknown(files);
  unpack_host::test_tobacco_module_checks_unknown(files);
  unpack_host::test_edition_packed_and_mixed(files);
  std::printf("IngredientUnpackHost: %u checks, %u failures\n", unpack_host::checks,
              unpack_host::failures);
  return unpack_host::failures ? 1 : 0;
}
