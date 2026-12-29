#ifndef WEB_UI_H
#define WEB_UI_H

#include <Arduino.h>

extern bool forceExactFolder;
extern volatile bool pendingSkipReboot;
extern volatile int queuedItemIndex;

void buildWebCatalog();
void setWebCurrentItem(const char *name);
String getItemNameById(int id);
char consumeWebIrCommand();
void startWebInterface();
void processWebCommands();
void commitSkipsAndReboot();

#endif
