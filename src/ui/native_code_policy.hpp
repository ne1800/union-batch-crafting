// SPDX-License-Identifier: MIT
#pragma once
#include "ubc/engine/windows_probe.hpp"
#include "ubc/ui/crafting_menu_code.hpp"
#include <cwchar>

namespace ubc::ui_code {
namespace w = ubc::windows_probe;
namespace ui = ubc::crafting_ui;
namespace guard = ubc::call_only;
struct Reference {
  const std::uint8_t* view{};
  std::size_t size{};

  Reference() noexcept {
    wchar_t path[32768]{};
    const auto length = GetModuleFileNameW(nullptr, path, 32768);
    if (!length || length >= 32768 || !w::player_image_header())
      return;
    const auto file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                  FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
      return;
    LARGE_INTEGER bytes{};
    if (GetFileSizeEx(file, &bytes) && bytes.QuadPart > 0 && bytes.QuadPart <= 64 * 1024 * 1024) {
      const auto mapping = CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
      if (mapping) {
        view = static_cast<const std::uint8_t*>(MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0));
        size = static_cast<std::size_t>(bytes.QuadPart);
        CloseHandle(mapping);
      }
    }
    CloseHandle(file);
  }
  ~Reference() {
    if (view)
      UnmapViewOfFile(view);
  }
};

inline bool original(void*, std::uint32_t address, void* out, std::size_t size) noexcept {
  static const Reference image;
  if (!image.view || address < ubc::native_menu::image_base)
    return false;
  // These .text RVAs are also raw offsets in the profiled executable. The caller
  // authenticates each complete function against the compiled digest before use.
  const auto offset = address - ubc::native_menu::image_base;
  if (offset > image.size || size > image.size - offset)
    return false;
  std::memcpy(out, image.view + offset, size);
  return true;
}

inline bool module(void* own, std::uint32_t address, std::size_t size, bool executable,
                   guard::Module& result) noexcept {
  MEMORY_BASIC_INFORMATION page{};
  const auto ptr = reinterpret_cast<const void*>(address);
  struct Lease {
    HMODULE value{};
    ~Lease() {
      if (value)
        FreeLibrary(value);
    }
  } lease;
  auto& loaded = lease.value;
  if (!address || VirtualQuery(ptr, &page, sizeof(page)) != sizeof(page) ||
      page.Type != MEM_IMAGE ||
      !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                          reinterpret_cast<LPCWSTR>(address), &loaded) ||
      page.AllocationBase != loaded)
    return false;
  result.base = reinterpret_cast<std::uint32_t>(loaded);
  wchar_t path[2048]{};
  const auto len = GetModuleFileNameW(loaded, path, 2048);
  if (!len || len >= 2048)
    return false;
  const auto* name = std::wcsrchr(path, L'\\');
  name = name ? name + 1 : path;
  for (std::size_t i = 0; i + 1 < sizeof(result.name) && name[i]; ++i)
    result.name[i] = name[i] >= 32 && name[i] < 127 && name[i] != '"' && name[i] != '\\'
                         ? static_cast<char>(name[i])
                         : '_';
  if (loaded == own || (executable && loaded == GetModuleHandleW(nullptr)) ||
      !w::readable(ptr, size, executable))
    return false;
  IMAGE_DOS_HEADER dos{};
  IMAGE_NT_HEADERS32 nt{};
  const auto base = result.base;
  if (!w::copy_memory(nullptr, base, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE ||
      dos.e_lfanew < static_cast<LONG>(sizeof(dos)) || dos.e_lfanew > 65536 ||
      base > UINT32_MAX - static_cast<DWORD>(dos.e_lfanew) - sizeof(nt))
    return false;
  const auto header = base + dos.e_lfanew;
  if (!w::copy_memory(nullptr, header, &nt, sizeof(nt)) || nt.Signature != IMAGE_NT_SIGNATURE ||
      nt.FileHeader.Machine != IMAGE_FILE_MACHINE_I386 ||
      nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC ||
      nt.FileHeader.SizeOfOptionalHeader != sizeof(nt.OptionalHeader) ||
      nt.FileHeader.NumberOfSections > 96)
    return false;
  const auto rva = address - base;
  if (rva >= nt.OptionalHeader.SizeOfImage || size > nt.OptionalHeader.SizeOfImage - rva)
    return false;
  for (unsigned i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
    IMAGE_SECTION_HEADER section{};
    const auto offset = sizeof(nt) + i * sizeof(section);
    if (offset > UINT32_MAX - header ||
        !w::copy_memory(nullptr, header + offset, &section, sizeof(section)))
      return false;
    const auto length = section.Misc.VirtualSize;
    if (guard::in_section(rva, size, section.VirtualAddress, length)) {
      if (executable && !(section.Characteristics & IMAGE_SCN_MEM_EXECUTE))
        return false;
      HMODULE retained{};
      return GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                    GET_MODULE_HANDLE_EX_FLAG_PIN,
                                reinterpret_cast<LPCWSTR>(address), &retained) &&
             retained == loaded;
    }
  }
  return false;
}
inline bool protected_range(std::uint32_t from, std::size_t length) noexcept {
  return w::owned_code_ranges.intersects(from, length);
}

template <typename Work> bool attempt(Work&& work) noexcept {
  __try {
    work();
    return true;
  } __except (EXCEPTION_EXECUTE_HANDLER) {
    return false;
  }
}

inline void configure(HMODULE own, bool strict, void (*report)(const guard::Change&) noexcept) {
  static ui::CodePolicy policy;
  policy = {{nullptr, original},
            {{own, w::copy_memory},
             module,
             protected_range,
             report,
             []() noexcept { return w::owned_code_ranges.complete; }},
            strict};
  ui::active_policy = &policy;
}
inline void use_default_if_needed() noexcept {
  if (ui::active_policy)
    return;
  MEMORY_BASIC_INFORMATION image{};
  if (VirtualQuery(&ui::active_policy, &image, sizeof(image)) == sizeof(image))
    configure(static_cast<HMODULE>(image.AllocationBase), true, nullptr);
}
} // namespace ubc::ui_code
