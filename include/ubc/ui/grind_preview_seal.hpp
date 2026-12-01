// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/stations/grind/grind_preview_batch.hpp"
#include "ubc/ui/crafting_preview_cache.hpp"

namespace ubc {
inline bool seal_grind_preview(grind_preview_batch::detail::ReadSet& ledger,
                               const ReadOnlyMemory& pages, CraftingPreviewCache* cache) noexcept {
  if (!cache)
    return ledger.seal(&pages);
  const bool ok =
      ledger.seal(&pages, {cache, [](void* context, std::uint32_t address, std::size_t length,
                                     const std::uint8_t* actual) noexcept {
                             static_cast<CraftingPreviewCache*>(context)->seal_mismatch(
                                 address, length, actual);
                           }});
  if (!ok)
    cache->abort_recording(
        {"seal", "reader_issue", 0, 0, 0, 0, static_cast<std::uint32_t>(ledger.issue())});
  return ok;
}
} // namespace ubc
