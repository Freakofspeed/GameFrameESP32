#ifndef SD_EXTRAS_H
#define SD_EXTRAS_H

#include <Arduino.h>

void loadSkipList();
bool isItemSkipped(const char *name);
void replaceSkipList(const String &newlineList);
bool extractZipToSd(const char *zipPath, const char *fallbackFolder);
void logSdError(const char *context, const char *detail);

#endif
