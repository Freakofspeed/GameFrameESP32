#ifndef SD_EXTRAS_H
#define SD_EXTRAS_H

#include <Arduino.h>

void loadSkipList();
bool isItemSkipped(const char *name);
void toggleItemSkip(const char *name);
bool extractZipToSd(const char *zipPath, const char *fallbackFolder);

#endif
