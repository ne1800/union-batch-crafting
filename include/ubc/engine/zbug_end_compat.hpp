// SPDX-License-Identifier: MIT
#pragma once

#include "ubc/catalogs/lhiver_recipe_profile.hpp"
#include "ubc/engine/read_only_memory.hpp"
#include "ubc/core/sha256.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace ubc::zbug_end_compat {
// Module identities also label observations of tested builds.
inline constexpr std::uint32_t preferred_base=0x10000000;
inline constexpr std::uint32_t zbug_image_size=0x67000,union_image_size=0x438000;
inline constexpr std::uint32_t call_address=0x721e53,original_put_in_inv=0x749350;
inline constexpr std::array<std::uint8_t,5> original_call{{0xe8,0xf8,0x74,0x02,0x00}};
inline constexpr auto zbug_file_sha256=lhiver::digest_literal("50c3dc669a451dc084c4691b6e6fb7a39838d40627629e59e884579873811963");
inline constexpr auto union_file_sha256=lhiver::digest_literal("78d9312f07ebdf978d301fde63841ddcbe265b59cb7c2753e01d2dbdc5742888");
inline constexpr std::size_t max_code_size=512;
struct Module {
  std::uint32_t base=0,image_size=0;
  lhiver::Digest file_sha256{};
  bool mapping_verified=false;
};
struct Binding {
  Module zbug{}, union_core{};
  bool (*executable_target)(std::uint32_t target) noexcept = nullptr;
};
enum class Issue {none,range=2,unreadable,changed,code_hash=9};
struct Verification {bool valid=false;Issue issue=Issue::none;};
struct CodeRange {
  std::uint32_t rva,length;lhiver::Digest sha256;
  const std::uint16_t* relocations=nullptr;std::size_t relocation_count=0;
};
namespace detail {
inline bool range(std::uint32_t a,std::size_t n) noexcept {return a&&n&&n<=UINT64_C(0x100000000)-a;}
inline bool overlaps(std::uint32_t a,std::size_t an,std::uint32_t b,std::size_t bn) noexcept {
  return std::uint64_t{a}<std::uint64_t{b}+bn&&std::uint64_t{b}<std::uint64_t{a}+an;
}
inline std::uint32_t u32(const std::uint8_t* b) noexcept {
  return std::uint32_t{b[0]}|(std::uint32_t{b[1]}<<8u)|(std::uint32_t{b[2]}<<16u)|(std::uint32_t{b[3]}<<24u);
}
inline std::uint16_t u16(const std::uint8_t* b) noexcept {return static_cast<std::uint16_t>(unsigned{b[0]}|(unsigned{b[1]}<<8u));}
inline void word(std::uint8_t* out,std::uint32_t value) noexcept {
  for(unsigned i=0;i<4;++i)out[i]=static_cast<std::uint8_t>(value>>(i*8u));
}
inline lhiver::Digest digest(const void* data,std::size_t size) noexcept {Sha256 h;h.update(data,size);return h.finish();}
inline bool in_module(const Module& m,std::uint32_t offset,std::size_t n) noexcept {
  return range(m.base,m.image_size)&&n&&offset<m.image_size&&n<=m.image_size-offset;
}
inline bool mapped_plugin(const Module& m) noexcept {
  return m.mapping_verified&&range(m.base,m.image_size)&&!overlaps(m.base,m.image_size,0x400000,0x752000);
}
inline bool resolve_entry_hook(const ReadOnlyMemory& mem,std::uint32_t entry,
    bool (*executable_target)(std::uint32_t) noexcept,std::uint32_t& target) noexcept {
  target=0;
  if(!executable_target||!range(entry,5))return false;
  const auto read_jump=[&](std::uint32_t at,std::uint32_t& out) noexcept -> bool {
    std::array<std::uint8_t,5> a{},b{};
    if(!range(at,a.size())||!mem.copy(at,a.data(),a.size())||
       !mem.copy(at,b.data(),b.size())||a!=b)return false;
    if(a[0]==0xe9){
      out=at+5u+u32(a.data()+1);
      return executable_target(out);
    }
    if(a[0]==0xff&&a[1]==0x25){
      std::array<std::uint8_t,6> ia{},ib{};
      if(!range(at,ia.size())||!mem.copy(at,ia.data(),ia.size())||
         !mem.copy(at,ib.data(),ib.size())||ia!=ib)return false;
      const auto slot=u32(ia.data()+2);
      std::array<std::uint8_t,4> pa{},pb{};
      if(!range(slot,4)||!mem.copy(slot,pa.data(),4)||!mem.copy(slot,pb.data(),4)||pa!=pb)
        return false;
      out=u32(pa.data());
      return executable_target(out);
    }
    return false;
  };
  if(read_jump(entry,target))return true;
  std::array<std::uint8_t,2> sa{},sb{};
  if(!mem.copy(entry,sa.data(),2)||!mem.copy(entry,sb.data(),2)||sa!=sb||sa[0]!=0xeb)return false;
  const auto hop=static_cast<std::int64_t>(entry)+2+static_cast<std::int8_t>(sa[1]);
  if(hop<=0||hop>UINT32_MAX)return false;
  const auto next=static_cast<std::uint32_t>(hop);
  return executable_target(next)&&read_jump(next,target);
}
inline Verification fail(Issue issue) noexcept {return {false,issue};}
inline Verification okay() noexcept {return {true,Issue::none};}
inline Verification verify_code(const ReadOnlyMemory& mem,const Module& m,const CodeRange& wanted) noexcept {
  if(!wanted.length||wanted.length>max_code_size||!in_module(m,wanted.rva,wanted.length)||
    (wanted.relocation_count&&!wanted.relocations)||wanted.relocation_count>wanted.length/4)return fail(Issue::range);
  std::array<std::uint8_t,max_code_size> a{},b{};
  if(!mem.copy(m.base+wanted.rva,a.data(),wanted.length)||!mem.copy(m.base+wanted.rva,b.data(),wanted.length))return fail(Issue::unreadable);
  if(std::memcmp(a.data(),b.data(),wanted.length))return fail(Issue::changed);
  const auto delta=m.base-preferred_base;
  for(std::size_t i=0;i<wanted.relocation_count;++i){const auto offset=wanted.relocations[i];
    if(offset>wanted.length-4||(i&&offset<wanted.relocations[i-1]+4))return fail(Issue::range);
    word(a.data()+offset,u32(a.data()+offset)-delta);
  }
  return digest(a.data(),wanted.length)==wanted.sha256?okay():fail(Issue::code_hash);
}
} // namespace detail
} // namespace ubc::zbug_end_compat
