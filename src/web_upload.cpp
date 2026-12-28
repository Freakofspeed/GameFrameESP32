#include "web_upload.h"
#include "web_ui.h"
#include "sd_extras.h"
#include <SdFat.h>

extern SdFat sd;
extern SdFile myFile;
extern boolean framePowered, clockShown, clockAnimationActive;
extern byte displayMode;
extern int16_t folderIndex;
extern int numFolders, numGifs, totalItemCursor;

extern void scanGifsFolder();
extern void closeMyFile();
extern void nextImage();
extern void drawFrame();
extern bool startGifByIndex(int target);
extern bool isGifFilename(const char *name);

static volatile bool sdUploadRequested = false;
static volatile bool sdCore1Yielded = false;
static volatile bool webRefreshCatalog = false;

static SdFile uploadSdFile;
static String uploadedFileName = "";
static bool uploadIsZip = false;
static bool uploadSuccess = false;

static bool isZipFilename(const char *name) {
  if (!name || name[0] == '.') return false;
  size_t len = strlen(name);
  return (len >= 5 && strcasecmp(name + len - 4, ".zip") == 0);
}

static void recountBmpFolders() {
  sd.chdir("/");
  int count = 0;
  for (int idx = 0; idx < 256; idx++) {
    myFile.open(sd.vwd(), idx, O_READ);
    if (myFile.isDir()) {
      char chk[16];
      myFile.getName(chk, sizeof(chk));
      if (strcasecmp(chk, "GIFs") != 0 && strncasecmp(chk, "System Vol", 10) != 0) {
        count++;
      }
    }
    closeMyFile();
  }
  numFolders = count;
}

static void handleUploadData(WebServer &server) {
  HTTPUpload &up = server.upload();

  if (up.status == UPLOAD_FILE_START) {
    uploadSuccess = false;
    uploadIsZip = false;
    String rawName = up.filename;
    int slash = rawName.lastIndexOf('/');
    if (slash >= 0) rawName = rawName.substring(slash + 1);
    int bslash = rawName.lastIndexOf('\\');
    if (bslash >= 0) rawName = rawName.substring(bslash + 1);
    uploadedFileName = rawName;

    bool isGif = isGifFilename(uploadedFileName.c_str());
    bool isZip = isZipFilename(uploadedFileName.c_str());
    if (!isGif && !isZip) return;
    uploadIsZip = isZip;

    sdUploadRequested = true;
    unsigned long t0 = millis();
    while (!sdCore1Yielded && (millis() - t0 < 2000)) {
      vTaskDelay(pdMS_TO_TICKS(5));
    }

    sd.chdir("/");
    String destPath;
    if (uploadIsZip) {
      if (!sd.exists("/00system")) sd.mkdir("/00system");
      destPath = "/00system/upload.zip";
    } else {
      if (!sd.exists("/GIFs")) sd.mkdir("/GIFs");
      destPath = "/GIFs/" + uploadedFileName;
    }

    if (uploadSdFile.open(destPath.c_str(), O_CREAT | O_WRITE | O_TRUNC)) {
      uploadSuccess = true;
    } else {
      sdUploadRequested = false;
    }
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (uploadSuccess && uploadSdFile.isOpen()) {
      if (uploadSdFile.write(up.buf, up.currentSize) != up.currentSize) {
        uploadSuccess = false;
      }
    }
  } else if (up.status == UPLOAD_FILE_END) {
    if (uploadSdFile.isOpen()) {
      uploadSdFile.sync();
      uploadSdFile.close();
    }
    if (uploadSuccess && uploadIsZip) {
      String base = uploadedFileName.substring(0, uploadedFileName.length() - 4);
      base.replace(" ", "_");
      if (base.length() > 12) base = base.substring(0, 12);
      if (base.length() == 0) base = "anim_zip";
      uploadSuccess = extractZipToSd("/00system/upload.zip", base.c_str());
      sd.remove("/00system/upload.zip");
    }
    sdUploadRequested = false;
    if (uploadSuccess) webRefreshCatalog = true;
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    if (uploadSdFile.isOpen()) uploadSdFile.close();
    uploadSuccess = false;
    sdUploadRequested = false;
  }
}

static void handleUploadDone(WebServer &server) {
  if (uploadSuccess) {
    unsigned long t0 = millis();
    while (webRefreshCatalog && (millis() - t0 < 2000)) {
      vTaskDelay(pdMS_TO_TICKS(10));
    }
    server.send(200, "application/json", "{\"ok\":true,\"name\":\"" + uploadedFileName + "\"}");
  } else {
    server.send(400, "application/json", "{\"ok\":false,\"err\":\"Invalid GIF/ZIP or SD write error\"}");
  }
}

void registerUploadRoutes(WebServer &server) {
  server.on(
      "/api/upload",
      HTTP_POST,
      [&server]() { handleUploadDone(server); },
      [&server]() { handleUploadData(server); });

  server.on("/api/errorlog", HTTP_GET, [&server]() {
    sdUploadRequested = true;
    unsigned long t0 = millis();
    while (!sdCore1Yielded && (millis() - t0 < 2000)) {
      vTaskDelay(pdMS_TO_TICKS(5));
    }

    server.sendHeader("Content-Disposition", "attachment; filename=\"error.log\"");
    SdFile f;
    if (f.open("/00system/error.log", O_READ)) {
      server.setContentLength(f.fileSize());
      server.send(200, "text/plain", "");
      WiFiClient client = server.client();
      uint8_t buf[256];
      int n = 0;
      while ((n = f.read(buf, sizeof(buf))) > 0) {
        client.write(buf, n);
      }
      f.close();
    } else {
      server.send(200, "text/plain", "No errors logged.\r\n");
    }

    sdUploadRequested = false;
  });
}

void handleUploadCore1Tasks() {
  if (sdUploadRequested) {
    sdCore1Yielded = true;
    while (sdUploadRequested) {
      delay(5);
    }
    sdCore1Yielded = false;
  }

  if (webRefreshCatalog) {
    recountBmpFolders();
    scanGifsFolder();
    buildWebCatalog();
    webRefreshCatalog = false;

    if (!uploadIsZip && numGifs > 0 && framePowered) {
      SdFile dir, entry;
      if (dir.open("/GIFs", O_READ)) {
        int idx = 0;
        while (entry.openNext(&dir, O_READ)) {
          char fname[64];
          entry.getName(fname, sizeof(fname));
          if (!entry.isDir() && isGifFilename(fname)) {
            if (strcasecmp(fname, uploadedFileName.c_str()) == 0) {
              entry.close();
              dir.close();
              displayMode = 0;
              clockShown = false;
              clockAnimationActive = false;
              totalItemCursor = numFolders + idx;
              startGifByIndex(idx);
              break;
            }
            idx++;
          }
          entry.close();
        }
        if (dir.isOpen()) dir.close();
      }
    }
  }
}
