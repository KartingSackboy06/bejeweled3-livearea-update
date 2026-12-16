/**
 * @file        rex/core/dynlib_vita.cpp
 * @brief       DynamicLibrary backend for the PS Vita: there is no dynamic loading
 *
 * As on the Switch (dynlib_switch.cpp, which this follows): the eboot is one static executable, so every Load()
 * reports "not loaded" and the SDK's callers (the GPU plugin loader, which resolves the plugin statically on a
 * console, and the optional RenderDoc / SPIRV-Tools loaders) take their fallback.
 */

#include <rex/platform.h>
#include <rex/platform/dynlib.h>

static_assert(REX_PLATFORM_VITA, "This file is PS Vita-only");

namespace rex::platform {

DynamicLibrary::~DynamicLibrary() {
  Close();
}

DynamicLibrary::DynamicLibrary(DynamicLibrary&& other) noexcept : handle_(other.handle_) {
  other.handle_ = nullptr;
}

DynamicLibrary& DynamicLibrary::operator=(DynamicLibrary&& other) noexcept {
  if (this != &other) {
    Close();
    handle_ = other.handle_;
    other.handle_ = nullptr;
  }
  return *this;
}

bool DynamicLibrary::Load(const std::filesystem::path& path, SymbolResolution mode) {
  (void)path;
  (void)mode;
  Close();
  return false;
}

void DynamicLibrary::Close() {
  handle_ = nullptr;
}

void* DynamicLibrary::GetRawSymbol(const char* name) const {
  (void)name;
  return nullptr;
}

}  // namespace rex::platform
