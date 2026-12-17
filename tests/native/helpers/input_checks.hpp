// SPDX-License-Identifier: MIT
#pragma once
#include <cstdio>

namespace ubc::test {
struct InputChecks {
  unsigned checks = 0, failures = 0;
  void operator()(bool ok, const char* what, unsigned sample = 0) {
    ++checks;
    if (!ok && ++failures <= 10)
      std::fprintf(stderr, "FAIL: %s (sample %u)\n", what, sample);
  }
  int finish() const {
    std::printf("%u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
  }
};
} // namespace ubc::test
