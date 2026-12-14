// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/engine/script_relocation.hpp"

namespace ubc::player_scripts {

// Marcello's INIT_GLOBAL runs MEM_InitAll after Game_Init. These nine INTs
// are zero-initialized CONSTs in the DAT but are assignment targets in
// Ikarus. Keep the installation contract exact. At the station bind the
// initialized state only with independent evidence from the live handler.
struct IkarusBinding {
  using Handler = bool (*)(const ReadOnlyMemory&, std::uint32_t, std::uint32_t,
                           std::uint32_t) noexcept;
  Handler handler;
  // ASM cursor, internal stack, stream length, kernel module, GetProcAddress
  // and LoadLibrary caches, exception handler, VirtualProtect and its cache.
  static constexpr std::array<std::uint32_t, 9> refs{5605, 5593, 5606, 5772, 5767,
                                                     5761, 6495, 5785, 5788};
  using Words = std::array<std::uint32_t, refs.size()>;
  Words bound{};
  bool initialized = false;

  bool matches_bound(std::size_t slot, std::uint32_t value) const noexcept {
    // ASM_OPEN and ASMINT_POPCONTEXT replace the cursor and stream length.
    // validate() checks their consistency and stability on every observation.
    return !initialized || slot == 0 || slot == 2 || value == bound[slot];
  }

  struct Capture {
    Words words{}, names{};
    std::size_t seen = 0;
    std::uint32_t first = script_relocation::no_name;

    // Only the station's listed zero INT initializers can have a second
    // value. check_data must already have accepted every other field.
    std::size_t collect(const script_relocation::DataRecord& record, std::uint32_t ref,
                        std::uint32_t value, script_relocation::Issue issue) noexcept {
      if (record.type != 2 || record.flags != 1 || record.elements != 1 ||
          record.parent != script_relocation::no_name || !record.check_value || record.value ||
          record.check_text ||
          (issue != script_relocation::Issue::none &&
           issue != script_relocation::Issue::symbol_value))
        return refs.size();
      const auto found = std::find(refs.begin(), refs.end(), ref);
      if (found == refs.end())
        return refs.size();
      const auto slot = static_cast<std::size_t>(found - refs.begin());
      words[slot] = value;
      names[slot] = record.name;
      seen |= std::size_t{1} << slot;
      if (value && first == script_relocation::no_name)
        first = record.name;
      return slot;
    }
  };

  template <class Fail>
  bool validate(const ReadOnlyMemory& memory, const runtime_script::detail::Layout& layout,
                const Capture& capture, Fail fail) const noexcept {
    const auto& words = capture.words;
    if (capture.seen != (std::size_t{1} << words.size()) - 1)
      return fail(capture.first, "ikarus.complete", (1u << words.size()) - 1,
                  static_cast<unsigned>(capture.seen));
    namespace rs = runtime_script::detail;
    const auto cursor = words[0], stack = words[1], length = words[2], call = words[6];
    // ASM_CLOSE clears CURRRUN but can retain the last cursor and length.
    // The internal stack holds ASMINT_INTERNALSTACKSIZE (1024) words.
    if ((cursor == 0) != (length == 0) || cursor < length)
      return fail(capture.names[0], "ikarus.cursor", 1, 0);
    std::array<std::uint8_t, 4096> buffer{};
    if (cursor && !memory.copy(cursor - 1, buffer.data(), 1))
      return fail(capture.names[0], "ikarus.cursor_readable", 1, 0);
    if (stack % 4 || !memory.copy(stack, buffer.data(), buffer.size()))
      return fail(capture.names[1], "ikarus.stack_readable", 1, 0);
    // The cached calls and module are populated together by
    // MemoryProtectionOverride when installing the exception handler.
    for (std::size_t i = 3; i < words.size(); ++i)
      if (!memory.copy(words[i], buffer.data(), 1))
        return fail(capture.names[i], "ikarus.cache_readable", 1, 0);
    std::uint32_t target = 0;
    if (!memory.copy(0x791963, &target, sizeof(target)) || target != call)
      return fail(capture.names[6], "ikarus.target", call, target);
    if (!handler || !handler(memory, call, words[3], words[7]))
      return fail(capture.names[6], "ikarus.handler", 1, 0);
    // Even the stream words must stay stable within this check.
    for (std::size_t i = 0; i < refs.size(); ++i) {
      rs::Symbol symbol{};
      const auto issue = rs::lookup(memory, layout, refs[i], symbol);
      if (issue != runtime_script::Issue::none)
        return fail(capture.names[i], "ikarus.lookup", 0, static_cast<unsigned>(issue));
      if (symbol.data != words[i])
        return fail(capture.names[i], "ikarus.stable", words[i], symbol.data);
    }
    if (!memory.copy(0x791963, &target, sizeof(target)))
      return fail(capture.names[6], "ikarus.target_readable", 1, 0);
    return target == call || fail(capture.names[6], "ikarus.target", call, target);
  }
};

} // namespace ubc::player_scripts
