// SPDX-License-Identifier: MIT
#pragma once

#include <cstddef>
#include <cstdint>

namespace ubc {

// Keep call sites from the public source tree identifiable in a player log.
// The Windows compiler supplies the basename directly, even for absolute includes.
struct ReadSite {
  const char* file = nullptr;
  unsigned line = 0, column = 0;
  const char* field = nullptr;
  static constexpr ReadSite here(const char* field = nullptr,
#ifdef __has_builtin
#if __has_builtin(__builtin_FILE_NAME)
                                 const char* file = __builtin_FILE_NAME(),
#else
                                 const char* file = __builtin_FILE(),
#endif
#else
                                 const char* file = __builtin_FILE(),
#endif
                                 unsigned line = __builtin_LINE(),
#ifdef __has_builtin
#if __has_builtin(__builtin_COLUMN)
                                 unsigned column = __builtin_COLUMN()
#else
                                 unsigned column = 0
#endif
#else
                                 unsigned column = 0
#endif
                                     ) noexcept {
    const char* name = file;
    for (const char* p = file; *p; ++p)
      if (*p == '/' || *p == '\\')
        name = p + 1;
    return {name, line, column, field};
  }
};

// Labels the first consumer of a recorded preview dependency. Nested readers
// restore their caller's label and ordinary readers never consult it.
struct ReadOrigin {
  inline static thread_local const char* current = "context";
  inline static thread_local std::uint32_t subject = 0;
  inline static thread_local ReadSite site{};
  const char* previous;
  std::uint32_t previous_subject;
  explicit ReadOrigin(const char* name, std::uint32_t index = 0) noexcept
      : previous(current), previous_subject(subject) {
    current = name;
    subject = index;
  }
  ~ReadOrigin() {
    current = previous;
    subject = previous_subject;
  }
  ReadOrigin(const ReadOrigin&) = delete;
  ReadOrigin& operator=(const ReadOrigin&) = delete;
};

// The reader copies exclusively from a 32-bit address space. It must
// check the readability of the entire region; this interface checks
// its representation and performs no native memory accesses itself.
struct ReadOnlyMemory {
  void* context;
  bool (*read)(void*, std::uint32_t, void*, std::size_t) noexcept;

  // A display reader may request just the parser fields consumed by read_layout.
  // Full live readers retain their original contiguous observation.
  bool (*precise_parser_reads)() noexcept = nullptr;

  // A resting display (alchemy or grindstone) can check temporary script instances
  // within one capture without making their values dependencies of subsequent frames.
  const ReadOnlyMemory* (*frame_instances)() noexcept = nullptr;

  bool (*record_sites)() noexcept = nullptr;
  // A resting display may retain a live reserve check in place of exact
  // inter-frame free-list addresses. Full readers use their original source.
  const ReadOnlyMemory* (*frame_pool)(std::uint32_t, std::uint32_t) noexcept = nullptr;

  bool copy(std::uint32_t address, void* output, std::size_t size,
            ReadSite site = ReadSite::here()) const noexcept {
    if (!address || !read || (size && !output))
      return false;
    if (!size)
      return true;
    if (size - 1 > UINT32_MAX - address)
      return false;
    if (!record_sites || !record_sites())
      return read(context, address, output, size);
    const auto previous = ReadOrigin::site;
    ReadOrigin::site = site;
    const bool ok = read(context, address, output, size);
    ReadOrigin::site = previous;
    return ok;
  }
};

} // namespace ubc
