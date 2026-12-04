// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/engine/packed_inventory.hpp"
#include <algorithm>

namespace ubc {
// A category unpack may merge stacks or replace their objects. Compare quantities by
// live parser index for every instance, including ingredients outside the catalogue.
class GrindUnpackBalance {
public:
  template <class Resolve>
  bool capture(const PackedInventoryWorkspace& work, std::uint32_t listed, std::uint32_t packed,
               std::uint32_t length, Resolve resolve) noexcept {
    if (listed > rows_.size() || packed > rows_.size() - listed ||
        length > max_packed_inventory_bytes || work.packed_bytes[length])
      return false;
    for (std::size_t i = 0; i < listed; ++i)
      rows_[i] = listed_row(work.records[i]);
    std::uint32_t pos = 0;
    for (std::size_t i = 0; i < packed; ++i) {
      packed_detail::PackEntry entry;
      if (packed_detail::next_entry(work.packed_bytes.data(), length, pos, entry) !=
              PackedInventoryIssue::none ||
          entry.active)
        return false;
      const auto symbol = resolve(entry.name);
      if (symbol == UINT32_MAX)
        return false;
      rows_[listed + i] = {symbol, entry.amount};
    }
    if (pos != length)
      return false;
    const auto end = rows_.begin() + listed + packed;
    std::sort(rows_.begin(), end, [](auto a, auto b) { return a.symbol < b.symbol; });
    count_ = 0;
    for (auto it = rows_.begin(); it != end; ++it) {
      if (!count_ || rows_[count_ - 1].symbol != it->symbol)
        rows_[count_++] = *it;
      else {
        auto& amount = rows_[count_ - 1].amount;
        if (it->amount > static_cast<std::uint32_t>(INT32_MAX) - amount)
          return false;
        amount += it->amount;
      }
    }
    return true;
  }

  bool matches(const PackedInventoryWorkspace& work, std::uint32_t listed) noexcept {
    const auto end = rows_.begin() + count_;
    for (std::size_t i = 0; i < listed; ++i) {
      const auto current = listed_row(work.records[i]);
      const auto row = std::lower_bound(rows_.begin(), end, current.symbol,
                                        [](auto r, auto symbol) { return r.symbol < symbol; });
      if (row == end || row->symbol != current.symbol || row->amount < current.amount)
        return false;
      row->amount -= current.amount;
    }
    return std::all_of(rows_.begin(), end, [](auto row) { return row.amount == 0; });
  }

private:
  struct Stock {
    std::uint32_t symbol, amount;
  };
  static Stock listed_row(const packed_detail::ListRecord& record) noexcept {
    return {packed_detail::little_u32(record.item_fields.data() + 4),
            packed_detail::little_u32(record.item_fields.data())};
  }
  std::array<Stock, max_packed_inventory_nodes> rows_{};
  std::size_t count_ = 0;
};
} // namespace ubc
