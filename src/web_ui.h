#ifndef WEB_UI_H
#define WEB_UI_H

#include <Arduino.h>

extern bool forceExactFolder;

void buildWebCatalog();
void setWebCurrentItem(const char *name);
void startWebInterface();
void processWebCommands();

#endif
