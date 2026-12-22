#include "SleepScreenCache.h"

#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <HalStorage.h>
#include <Logging.h>

#include "CrossPointSettings.h"

uint32_t SleepScreenCache::hashKey(const std::string& sourcePath, const uint32_t fileSize, const uint32_t modified) {
  uint32_t hash = 2166136261u;
  for (char c : sourcePath) {
    hash ^= static_cast<uint8_t>(c);
    hash *= 16777619u;
  }
  // Two pictures of the same dimensions have the same BMP size, so the date is
  // what tells a replaced picture from the old one.
  for (const uint32_t value : {fileSize, modified}) {
    for (int i = 0; i < 4; i++) {
      hash ^= static_cast<uint8_t>((value >> (i * 8)) & 0xFF);
      hash *= 16777619u;
    }
  }
  hash ^= static_cast<uint8_t>(SETTINGS.sleepScreenCoverFilter);
  hash *= 16777619u;
  hash ^= static_cast<uint8_t>(SETTINGS.sleepScreenCoverMode);
  hash *= 16777619u;
  return hash;
}

std::string SleepScreenCache::getCachePath(const std::string& sourcePath) {
  HalFile file;
  if (!Storage.openFileForRead("SLC", sourcePath, file)) {
    return {};
  }
  const uint32_t size = file.fileSize();
  const uint32_t modified = file.modificationTime();
  file.close();
  if (size == 0) {
    return {};
  }
  char filename[64];
  snprintf(filename, sizeof(filename), "%s/%08x.raw", CACHE_DIR,
           static_cast<unsigned>(hashKey(sourcePath, size, modified)));
  return std::string(filename);
}

bool SleepScreenCache::load(GfxRenderer& renderer, const std::string& sourcePath) {
  const auto path = getCachePath(sourcePath);
  if (path.empty()) {
    return false;
  }

  HalFile file;
  if (!Storage.openFileForRead("SLC", path, file)) {
    return false;
  }

  const uint32_t bufferSize = display.getBufferSize();
  if (file.fileSize() != bufferSize) {
    LOG_ERR("SLC", "Invalid cache size for %s", path.c_str());
    file.close();
    Storage.remove(path.c_str());
    return false;
  }

  uint8_t* frameBuffer = renderer.getFrameBuffer();
  const int bytesRead = file.read(frameBuffer, bufferSize);
  file.close();

  if (bytesRead != static_cast<int>(bufferSize)) {
    LOG_ERR("SLC", "Incomplete cache read for %s", path.c_str());
    return false;
  }

  LOG_DBG("SLC", "Loaded cache: %s", path.c_str());
  return true;
}

void SleepScreenCache::save(const GfxRenderer& renderer, const std::string& sourcePath) {
  Storage.mkdir(CACHE_DIR);

  const auto path = getCachePath(sourcePath);
  if (path.empty()) {
    return;
  }

  HalFile file;
  if (!Storage.openFileForWrite("SLC", path, file)) {
    LOG_ERR("SLC", "Could not open cache file %s", path.c_str());
    return;
  }

  const uint32_t bufferSize = display.getBufferSize();
  const uint8_t* frameBuffer = renderer.getFrameBuffer();
  const size_t bytesWritten = file.write(frameBuffer, bufferSize);
  file.close();

  if (bytesWritten != bufferSize) {
    LOG_ERR("SLC", "Incomplete cache write for %s", path.c_str());
    Storage.remove(path.c_str());
    return;
  }

  LOG_DBG("SLC", "Saved cache: %s", path.c_str());
}

int SleepScreenCache::invalidateAll() {
  auto dir = Storage.open(CACHE_DIR);
  if (!dir || !dir.isDirectory()) {
    if (dir) {
      dir.close();
    }
    return 0;
  }

  int count = 0;
  char name[128];
  for (auto file = dir.openNextFile(); file; file = dir.openNextFile()) {
    file.getName(name, sizeof(name));
    file.close();
    const auto fullPath = std::string(CACHE_DIR) + "/" + name;
    if (Storage.remove(fullPath.c_str())) {
      count++;
    }
  }
  dir.close();
  return count;
}
