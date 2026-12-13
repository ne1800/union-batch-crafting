// SPDX-License-Identifier: MIT
// Runs ubc::generic_entry::classify on a code image for the local parity test.
//
//   generic_entry_probe CODE ROLES QUERIES [--branches]
//
// CODE holds the raw parser code, ROLES lines "symbol role" with the numbers
// of ubc::generic_entry::External, QUERIES lines "start end_text". Prints one
// line "kind creates removes closes_station" per query, optionally followed
// by may_stay_open.
#include "ubc/engine/generic_entry.hpp"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <unordered_map>
#include <vector>

namespace ge = ubc::generic_entry;

int main(int argc, char** argv) {
  const bool branches = argc == 5 && !std::strcmp(argv[4], "--branches");
  if (argc != 4 && !branches) {
    std::fprintf(stderr, "usage: %s CODE ROLES QUERIES [--branches]\n", argv[0]);
    return 2;
  }
  std::ifstream code_file(argv[1], std::ios::binary);
  const std::vector<std::uint8_t> code((std::istreambuf_iterator<char>(code_file)),
                                       std::istreambuf_iterator<char>());
  std::unordered_map<std::uint32_t, ge::External> roles;
  std::ifstream role_file(argv[2]);
  std::uint32_t symbol = 0;
  unsigned role = 0;
  while (role_file >> symbol >> role)
    roles[symbol] = static_cast<ge::External>(role);
  static const char* const kinds[] = {"crafting", "navigation", "ending", "other", "unreadable"};
  std::ifstream query_file(argv[3]);
  std::uint32_t start = 0;
  unsigned end_text = 0;
  while (query_file >> start >> end_text) {
    const auto verdict = ge::classify(
        start, end_text != 0,
        [&](std::uint32_t offset, std::uint8_t* out, std::size_t count) {
          if (offset > code.size() || count > code.size() - offset)
            return false;
          std::memcpy(out, code.data() + offset, count);
          return true;
        },
        [&](std::uint32_t index) {
          const auto found = roles.find(index);
          return found == roles.end() ? ge::External::other : found->second;
        });
    std::printf("%s %d %d %d%s\n", kinds[static_cast<int>(verdict.kind)], verdict.creates ? 1 : 0,
                verdict.removes ? 1 : 0, verdict.closes_station ? 1 : 0,
                branches ? (verdict.may_stay_open ? " 1" : " 0") : "");
  }
  return 0;
}
