// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/stations/bow/bow_item_native.hpp"

namespace ubc::bow_item_renderer {
namespace native = bow_item_native;
using Module = zbug_end_compat::Module;
using Issue = native::Issue;
inline constexpr std::uint32_t image_size = 0xfd000;
inline constexpr auto file_sha256 =
    lhiver::digest_literal("551862f85332321f6f4601feac555ca04f400bf816dd055bfe3230c45dcfd40a");
struct ForwardEvidence {
  bool verified = false;
  Issue issue = Issue::none;
  std::array<std::uint32_t, 2> trampolines{};
};
inline bool same(const ForwardEvidence& a, const ForwardEvidence& b) noexcept {
  return a.verified && b.verified && a.trampolines == b.trampolines;
}
inline ForwardEvidence
verify_forwarding(const ReadOnlyMemory& memory, const Module& module,
                  bool (*executable_target)(std::uint32_t) noexcept) noexcept {
  ForwardEvidence out;
  if (!executable_target) {
    out.issue = Issue::dispatch;
    return out;
  }
  if (module.mapping_verified &&
      (!zbug_end_compat::detail::mapped_plugin(module) ||
       !alchemy_extra_dependencies::detail::pe(memory, module, 0, 0, false, false).valid)) {
    out.issue = Issue::module;
    return out;
  }
  for (unsigned pass = 0; pass < 2; ++pass) {
    ForwardEvidence current;
    for (std::size_t i = 0; i < 2; ++i) {
      const auto& engine = native::engine_ranges[15 + i];
      std::uint32_t target = engine.address;
      if (!executable_target(engine.address)) {
        out.verified = false;
        out.issue = Issue::dispatch;
        return out;
      }
      if (!native::detail::plain(memory, engine).verified) {
        if (!zbug_end_compat::detail::resolve_entry_hook(memory, engine.address, executable_target,
                                                         target)) {
          out.verified = false;
          out.issue = Issue::dispatch;
          return out;
        }
      }
      current.trampolines[i] = target;
    }
    current.verified = true;
    if (pass && !same(out, current)) {
      out.verified = false;
      out.issue = Issue::changed;
      return out;
    }
    out = current;
  }
  return out;
}
} // namespace ubc::bow_item_renderer
