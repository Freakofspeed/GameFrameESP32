#include "sd_extras.h"
#include <SdFat.h>
#include <TimeLib.h>
#include <vector>

#if __has_include(<esp32/rom/miniz.h>)
  #include <esp32/rom/miniz.h>
#else
  #include <rom/miniz.h>
#endif

extern SdFat sd;
static std::vector<String> skippedItems;

static void saveSkipList() {
  sd.chdir("/");
  if (!sd.exists("/00system")) sd.mkdir("/00system");
  SdFile f;
  if (f.open("/00system/skip.txt", O_CREAT | O_WRITE | O_TRUNC)) {
    for (const auto &item : skippedItems) {
      f.println(item);
    }
    f.sync();
    f.close();
  }
}

void loadSkipList() {
  skippedItems.clear();
  sd.chdir("/");
  SdFile f;
  if (!f.open("/00system/skip.txt", O_READ)) return;
  char line[64];
  while (f.fgets(line, sizeof(line)) > 0) {
    String s = String(line);
    s.trim();
    if (s.length() > 0) skippedItems.push_back(s);
  }
  f.close();
  Serial.printf("Loaded %d skipped items.\n", (int)skippedItems.size());
}

bool isItemSkipped(const char *name) {
  if (!name || !name[0]) return false;
  for (const auto &item : skippedItems) {
    if (item.equalsIgnoreCase(name)) return true;
  }
  return false;
}

void replaceSkipList(const String &newlineList) {
  skippedItems.clear();
  int start = 0;
  while (start < (int)newlineList.length()) {
    int end = newlineList.indexOf('\n', start);
    if (end < 0) end = newlineList.length();
    String line = newlineList.substring(start, end);
    line.trim();
    if (line.length() > 0) skippedItems.push_back(line);
    start = end + 1;
  }
  saveSkipList();
}


static uint16_t rd16(const uint8_t *p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }
static uint32_t rd32(const uint8_t *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void ensureParentDirs(const String &fullPath) {
  int pos = 1;
  while ((pos = fullPath.indexOf('/', pos)) != -1) {
    String sub = fullPath.substring(0, pos);
    if (!sd.exists(sub.c_str())) sd.mkdir(sub.c_str());
    pos++;
  }
}

bool extractZipToSd(const char *zipPath, const char *fallbackFolder) {
  sd.chdir("/");
  SdFile zf;
  if (!zf.open(zipPath, O_READ)) return false;

  uint32_t fSize = zf.fileSize();
  uint32_t searchLen = fSize < 4096 ? fSize : 4096;
  uint8_t *tail = (uint8_t *)malloc(searchLen);
  if (!tail) { zf.close(); return false; }

  zf.seekSet(fSize - searchLen);
  zf.read(tail, searchLen);

  int eocdPos = -1;
  for (int i = (int)searchLen - 22; i >= 0; i--) {
    if (rd32(tail + i) == 0x06054b50) { eocdPos = i; break; }
  }
  if (eocdPos < 0) { free(tail); zf.close(); return false; }

  uint16_t totalEntries = rd16(tail + eocdPos + 10);
  uint32_t cdOffset = rd32(tail + eocdPos + 16);
  free(tail);

  int extractedCount = 0;
  uint32_t curCd = cdOffset;

  for (uint16_t i = 0; i < totalEntries; i++) {
    uint8_t cd[46];
    zf.seekSet(curCd);
    if (zf.read(cd, 46) != 46 || rd32(cd) != 0x02014b50) break;

    uint16_t method = rd16(cd + 10);
    uint32_t compSize = rd32(cd + 20);
    uint32_t uncompSize = rd32(cd + 24);
    uint16_t nameLen = rd16(cd + 28);
    uint16_t extraLen = rd16(cd + 30);
    uint16_t commentLen = rd16(cd + 32);
    uint32_t localOffset = rd32(cd + 42);

    char rawName[128] = {0};
    uint16_t readNameLen = nameLen < 127 ? nameLen : 127;
    zf.read(rawName, readNameLen);
    curCd += 46 + nameLen + extraLen + commentLen;

    String entryName = String(rawName);
    entryName.replace("\\", "/");
    while (entryName.startsWith("/")) entryName.remove(0, 1);

    if (entryName.length() == 0 || entryName.endsWith("/") ||
        entryName.indexOf("..") >= 0 || entryName.startsWith("__MACOSX") ||
        entryName.indexOf("/.") >= 0 || entryName.startsWith(".")) {
      continue;
    }

    // Wrap loose root files into /<fallbackFolder>/
    String destPath = (entryName.indexOf('/') < 0)
                        ? ("/" + String(fallbackFolder) + "/" + entryName)
                        : ("/" + entryName);

    if (uncompSize > 65536 || (method != 0 && method != 8)) continue;

    uint8_t lh[30];
    zf.seekSet(localOffset);
    if (zf.read(lh, 30) != 30 || rd32(lh) != 0x04034b50) continue;
    uint32_t dataOffset = localOffset + 30 + rd16(lh + 26) + rd16(lh + 28);

    uint8_t *compBuf = (uint8_t *)malloc(compSize > 0 ? compSize : 1);
    if (!compBuf) continue;
    zf.seekSet(dataOffset);
    zf.read(compBuf, compSize);

    uint8_t *outBuf = compBuf;
    if (method == 8) {
      outBuf = (uint8_t *)malloc(uncompSize > 0 ? uncompSize : 1);
      if (!outBuf) { free(compBuf); continue; }
      size_t res = tinfl_decompress_mem_to_mem(outBuf, uncompSize, compBuf, compSize, 0);
      free(compBuf);
      if (res == TINFL_DECOMPRESS_MEM_TO_MEM_FAILED) { free(outBuf); continue; }
    }

    ensureParentDirs(destPath);
    SdFile outF;
    if (outF.open(destPath.c_str(), O_CREAT | O_WRITE | O_TRUNC)) {
      outF.write(outBuf, uncompSize);
      outF.sync();
      outF.close();
      extractedCount++;
      Serial.printf("Extracted: %s (%u bytes)\n", destPath.c_str(), uncompSize);
    }
    free(outBuf);
  }

  zf.close();
  return extractedCount > 0;
}
void logSdError(const char *context, const char *detail) {
  char line[160];
  snprintf(line, sizeof(line), "[%04d-%02d-%02d %02d:%02d:%02d] Item: %s | Error: %s",
           year(), month(), day(), hour(), minute(), second(),
           (context && context[0]) ? context : "unknown",
           (detail && detail[0]) ? detail : "read error");

  Serial.println(line);

  if (!sd.exists("/00system")) sd.mkdir("/00system");
  SdFile f;
  if (f.open("/00system/error.log", O_CREAT | O_WRITE | O_APPEND)) {
    f.println(line);
    f.sync();
    f.close();
  }
}
