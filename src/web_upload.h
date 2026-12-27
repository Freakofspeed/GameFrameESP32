#ifndef WEB_UPLOAD_H
#define WEB_UPLOAD_H

#include <WebServer.h>

void registerUploadRoutes(WebServer &server);
void handleUploadCore1Tasks();

#endif
