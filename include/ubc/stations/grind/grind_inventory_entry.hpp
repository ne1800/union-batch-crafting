// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/stations/alchemy/alchemy_extra_dependencies.hpp"

namespace ubc::grind_inventory_entry {
namespace dep = alchemy_extra_dependencies;
namespace z = zbug_end_compat;
inline constexpr dep::CodeRange unpack{
    0x710a20, 0x553,
    lhiver::digest_literal("cd313570e6834dfedb613224c15a31f528235f844d7b2dda8518a5aa3e2d5784"),
    dep::RangeKind::complete_function};
inline constexpr std::uint32_t put_call = 0x710e74;

inline bool verify(const ReadOnlyMemory& memory, const z::Binding& binding) noexcept {
  bool patched = false;
  std::uint32_t target = 0;
  const auto read_body = [&]() noexcept {
    return dep::detail::functional_patched_call(memory, unpack, put_call - unpack.address,
                                                z::original_put_in_inv, binding.executable_target,
                                                patched, target)
        .valid;
  };
  if (!read_body())
    return false;
  const auto first_patched = patched;
  const auto first_target = target;
  return read_body() && patched == first_patched && target == first_target;
}
} // namespace ubc::grind_inventory_entry
