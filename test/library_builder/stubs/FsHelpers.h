#pragma once

#include <cstdio>
#include <string>
#include <string_view>

#include "HalStorage.h"

namespace FsHelpers {
inline bool checkFileExtension(std::string_view path, const char* extension) { return path.ends_with(extension); }
inline bool hasEpubExtension(const std::string& path) { return checkFileExtension(path, ".epub"); }
inline bool hasXtcExtension(std::string_view path) {
  return checkFileExtension(path, ".xtc") || checkFileExtension(path, ".xtch");
}
// Test double: the in-memory storage is case-exact, so an existing directory resolves to itself.
inline bool resolveRootDirectoryIgnoreCase(const char* expectedPath, char* resolvedPath, size_t resolvedPathSize) {
  if (!Storage.exists(expectedPath)) return false;
  const int written = snprintf(resolvedPath, resolvedPathSize, "%s", expectedPath);
  return written > 0 && static_cast<size_t>(written) < resolvedPathSize;
}
}  // namespace FsHelpers
