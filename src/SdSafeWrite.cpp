#include "SdSafeWrite.h"

#include <SDCardManager.h>

#include <cstdio>

namespace tome {

bool sdWriteSafely(const char* path, const uint8_t* data, size_t length) {
  SDCardManager& sd = SDCardManager::getInstance();
  char tmp[96];
  snprintf(tmp, sizeof(tmp), "%s.tmp", path);
  FsFile f = sd.open(tmp, O_WRONLY | O_CREAT | O_TRUNC);
  if (!f) return false;
  const bool written = f.write(data, length) == length && f.sync();
  f.close();
  if (!written) {
    sd.remove(tmp);
    return false;
  }
  // A power cut at any point leaves a complete file (or a .bak that
  // recoverWrittenFile restores).
  if (!sd.replaceFile(tmp, path)) {
    sd.remove(tmp);
    return false;
  }
  return true;
}

bool sdMakeHiddenFolder(const char* folder) {
  SDCardManager& sd = SDCardManager::getInstance();
  if (!sd.exists(folder) && !sd.mkdir(folder)) return false;
  FsFile dir = sd.open(folder);
  if (dir) {
    dir.attrib(FS_ATTRIB_HIDDEN);  // dot names are already hidden on Mac / Linux
    dir.close();
  }
  return true;
}

}  // namespace tome
