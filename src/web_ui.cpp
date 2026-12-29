#include "web_ui.h"
#include "web_page.h"
#include "web_upload.h"
#include "web_game.h"
#include "sd_extras.h"
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <WiFiManager.h>
#include <EEPROM.h>
#include <Preferences.h>
#include <TimeLib.h>
#include <DS1307RTC.h>
#include <FastLED.h>
#include <SdFat.h>
#include <vector>
#include <algorithm>

extern SdFat sd;
extern SdFile myFile;
extern boolean framePowered, menuActive, clockShown, clockAnimationActive, clockSet, breakout;
extern byte playMode, displayMode, brightness, cycleTimeSetting;
extern int16_t folderIndex;
extern int chainIndex, numFolders;
extern char chainRootFolder[9];
extern char nextFolder[21];
extern bool isGifActive;
extern int numGifs;
extern int totalItemCursor;

extern void initGameFrame();
extern void framePowerDown();
extern void clearStripBuffer();
extern void stripSetBrightness();
extern void setCycleTime();
extern void saveSettingsToEEPROM();
extern void initClock();
extern void nextImage();
extern void drawFrame();
extern void closeMyFile();
extern void stopGifPlayback();
extern bool startGifByIndex(int target);
extern bool isGifFilename(const char *name);

bool forceExactFolder = false;
volatile bool pendingSkipReboot = false;
volatile int queuedItemIndex = -1;

struct CatalogEntry {
  int id;
  String name;
  String type;
  bool skip;
};

static std::vector<CatalogEntry> catalogEntries;
static WebServer webServer(80);
static portMUX_TYPE webMux = portMUX_INITIALIZER_UNLOCKED;

static String catalogJson = "[]";
static String currentItemName = "logo";
static String pendingSkipList = "";
static unsigned long skipRequestedTime = 0;

static volatile bool webCmdNext = false;
static volatile bool webCmdPowerToggle = false;
static volatile int webSetBrightness = -1;
static volatile int webSetPlayMode = -1;
static volatile int webSetCycleSetting = -1;
static volatile int webSetDisplayMode = -1;
static volatile int webSetClockSched = -1;
static volatile int webQueueIndex = -1;
static volatile bool webResetWifi = false;

static byte clockSchedule = 0;
static bool periodicClockActive = false;
static unsigned long periodicClockEndTime = 0;
static int lastTriggeredMinute = -1;

static Preferences uptimePrefs;
static uint32_t baseTotalUptimeSec = 0;
static unsigned long lastUptimeSaveMs = 0;
static volatile char webIrCommand = 'Z';

static void loadTotalUptime() {
  uptimePrefs.begin("gameframe", false);
  baseTotalUptimeSec = uptimePrefs.getULong("total_up", 0);
  lastUptimeSaveMs = millis();
}

static void saveTotalUptime() {
  uint32_t delta = (millis() - lastUptimeSaveMs) / 1000UL;
  if (delta > 0) {
    baseTotalUptimeSec += delta;
    lastUptimeSaveMs += delta * 1000UL;
    uptimePrefs.putULong("total_up", baseTotalUptimeSec);
  }
}

char consumeWebIrCommand() {
  portENTER_CRITICAL(&webMux);
  char c = webIrCommand;
  webIrCommand = 'Z';
  portEXIT_CRITICAL(&webMux);
  return c;
}


void setWebCurrentItem(const char *name) {
  portENTER_CRITICAL(&webMux);
  currentItemName = String(name);
  portEXIT_CRITICAL(&webMux);
}

String getItemNameById(int id) {
  if (id < 0) return "";
  portENTER_CRITICAL(&webMux);
  String res = "";
  for (size_t i = 0; i < catalogEntries.size(); i++) {
    if (catalogEntries[i].id == id) {
      res = catalogEntries[i].name;
      break;
    }
  }
  portEXIT_CRITICAL(&webMux);
  return res;
}

void buildWebCatalog() {
  std::vector<CatalogEntry> entries;
  int bmpCount = 0;

  SdFile rootDir, entry;
  if (rootDir.open("/", O_READ)) {
    while (entry.openNext(&rootDir, O_READ)) {
      if (entry.isDir()) {
        char dName[64];
        entry.getName(dName, sizeof(dName));
        if (strcasecmp(dName, "GIFs") != 0 && strncasecmp(dName, "System Vol", 10) != 0) {
          if (strcasecmp(dName, "00system") != 0) {
            entries.push_back({bmpCount, String(dName), "bmp", isItemSkipped(dName)});
          }
          bmpCount++;
        }
      }
      entry.close();
    }
    rootDir.close();
  }

  SdFile gDir, gEntry;
  if (gDir.open("/GIFs", O_READ)) {
    int gIdx = 0;
    while (gEntry.openNext(&gDir, O_READ)) {
      char gName[64];
      gEntry.getName(gName, sizeof(gName));
      if (!gEntry.isDir() && isGifFilename(gName)) {
        entries.push_back({numFolders + gIdx, String(gName), "gif", isItemSkipped(gName)});
        gIdx++;
      }
      gEntry.close();
    }
    gDir.close();
  }

  std::sort(entries.begin(), entries.end(), [](const CatalogEntry &a, const CatalogEntry &b) {
    return strcasecmp(a.name.c_str(), b.name.c_str()) < 0;
  });

  String json = "[";
  for (size_t i = 0; i < entries.size(); i++) {
    if (i > 0) json += ",";
    json += "{\"id\":" + String(entries[i].id) +
            ",\"name\":\"" + entries[i].name +
            "\",\"type\":\"" + entries[i].type +
            "\",\"skip\":" + (entries[i].skip ? "true" : "false") + "}";
  }
  json += "]";

  portENTER_CRITICAL(&webMux);
  catalogEntries = entries;
  catalogJson = json;
  portEXIT_CRITICAL(&webMux);
}

static void handleRoot() { webServer.send_P(200, "text/html", INDEX_HTML); }

static void handleStatus() {
  portENTER_CRITICAL(&webMux);
  String cur = currentItemName;
  portEXIT_CRITICAL(&webMux);

  int qId = queuedItemIndex;
  String qName = getItemNameById(qId);

  uint32_t curUp = millis() / 1000UL;
  uint32_t totUp = baseTotalUptimeSec + ((millis() - lastUptimeSaveMs) / 1000UL);
  
  String json = "{\"powered\":" + String(framePowered ? "true" : "false") +
                ",\"brightness\":" + String(brightness) +
                ",\"playMode\":" + String(playMode) +
                ",\"displayMode\":" + String(displayMode) +
                ",\"cycleSetting\":" + String(cycleTimeSetting) +
                ",\"clockSched\":" + String(clockSchedule) +
                ",\"pendingReboot\":" + String(pendingSkipReboot ? "true" : "false") +
                ",\"queuedId\":" + String(qId) +
                ",\"queuedName\":\"" + qName + "\"" +
                ",\"uptime\":" + String(curUp) +
                ",\"totalUptime\":" + String(totUp) +
                ",\"current\":\"" + cur + "\"}";
  webServer.send(200, "application/json", json);
}

static void handleCatalog() {
  portENTER_CRITICAL(&webMux);
  String json = catalogJson;
  portEXIT_CRITICAL(&webMux);
  webServer.send(200, "application/json", json);
}

static void handleCmd() {
  String act = webServer.arg("action");
  portENTER_CRITICAL(&webMux);
  if (act == "next") webCmdNext = true;
  else if (act == "power") webCmdPowerToggle = true;
  else if (act == "resetwifi") webResetWifi = true;
  else if (act == "clearqueue") queuedItemIndex = -1;
  else if (act == "ir_p") webIrCommand = 'P';
  else if (act == "ir_m") webIrCommand = 'M';
  else if (act == "ir_n") webIrCommand = 'N';
  else if (act == "ir_u") webIrCommand = 'U';
  else if (act == "ir_d") webIrCommand = 'D';
  portEXIT_CRITICAL(&webMux);
  webServer.send(200, "application/json", "{\"ok\":true}");
}

static void handleApplySkips() {
  String body = webServer.arg("plain");
  portENTER_CRITICAL(&webMux);
  pendingSkipList = body;
  pendingSkipReboot = true;
  skipRequestedTime = millis();
  portEXIT_CRITICAL(&webMux);
  webServer.send(200, "application/json", "{\"ok\":true}");
}

static void handleSet() {
  portENTER_CRITICAL(&webMux);
  if (webServer.hasArg("brightness")) webSetBrightness = webServer.arg("brightness").toInt();
  if (webServer.hasArg("playMode")) webSetPlayMode = webServer.arg("playMode").toInt();
  if (webServer.hasArg("cycle")) webSetCycleSetting = webServer.arg("cycle").toInt();
  if (webServer.hasArg("displayMode")) webSetDisplayMode = webServer.arg("displayMode").toInt();
  if (webServer.hasArg("clockSched")) webSetClockSched = webServer.arg("clockSched").toInt();
  portEXIT_CRITICAL(&webMux);
  webServer.send(200, "application/json", "{\"ok\":true}");
}

static void handleSelect() {
  if (webServer.hasArg("id")) {
    int id = webServer.arg("id").toInt();
    portENTER_CRITICAL(&webMux);
    webQueueIndex = id;
    portEXIT_CRITICAL(&webMux);
  }
  webServer.send(200, "application/json", "{\"ok\":true}");
}
static void syncNtpClock() {
  configTzTime("AEST-10AEDT,M10.1.0,M4.1.0/3", "au.pool.ntp.org", "pool.ntp.org");
  struct tm timeinfo;
  if (getLocalTime(&timeinfo, 5000)) {
    tmElements_t ntpTm;
    ntpTm.Year = CalendarYrToTm(timeinfo.tm_year + 1900);
    ntpTm.Month = timeinfo.tm_mon + 1;
    ntpTm.Day = timeinfo.tm_mday;
    ntpTm.Hour = timeinfo.tm_hour;
    ntpTm.Minute = timeinfo.tm_min;
    ntpTm.Second = timeinfo.tm_sec;
    time_t t = makeTime(ntpTm);
    RTC.set(t);
    setTime(t);
    clockSet = true;
    EEPROM.write(4, 1);
    EEPROM.commit();
  }
}

static void webServerTask(void *pvParameters) {
  for (;;) {
    webServer.handleClient();
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}

void startWebInterface() {
  loadTotalUptime();
  byte savedSched = EEPROM.read(5);
  if (savedSched <= 4) clockSchedule = savedSched;

  WiFi.mode(WIFI_STA);
  WiFiManager wm;
  wm.setConfigPortalTimeout(180);

  if (wm.autoConnect("GameFrame-Setup")) {
    Serial.print("Wi-Fi connected! Open http://");
    Serial.print(WiFi.localIP());
    Serial.println(" or http://gameframe.local");
    if (MDNS.begin("gameframe")) MDNS.addService("http", "tcp", 80);
    syncNtpClock();
  }

  webServer.on("/", HTTP_GET, handleRoot);
  webServer.on("/api/status", HTTP_GET, handleStatus);
  webServer.on("/api/catalog", HTTP_GET, handleCatalog);
  webServer.on("/api/cmd", HTTP_GET, handleCmd);
  webServer.on("/api/set", HTTP_GET, handleSet);
  webServer.on("/api/select", HTTP_GET, handleSelect);
  webServer.on("/api/apply_skips", HTTP_POST, handleApplySkips);
  registerUploadRoutes(webServer);
  registerGameRoutes(webServer);

  webServer.begin();
  xTaskCreatePinnedToCore(webServerTask, "WebServerTask", 8192, NULL, 1, NULL, 0);
}
void commitSkipsAndReboot() {
  if (!pendingSkipReboot) return;
  String listCopy;
  portENTER_CRITICAL(&webMux);
  listCopy = pendingSkipList;
  pendingSkipReboot = false;
  portEXIT_CRITICAL(&webMux);

  Serial.println(F("Sequence complete. Saving skip list and rebooting..."));
  clearStripBuffer();
  FastLED.show();
  replaceSkipList(listCopy);
  saveTotalUptime();
  delay(250);
  ESP.restart();
}

static void checkPeriodicClock() {
  if (!framePowered || menuActive || breakout || displayMode != 0) {
    periodicClockActive = false;
    return;
  }
  if (periodicClockActive) {
    if (millis() >= periodicClockEndTime) {
      periodicClockActive = false;
      clockShown = false;
      clockAnimationActive = false;
      nextFolder[0] = '\0';
      sd.chdir("/");
      bool resumedGif = false;
      if (numGifs > 0 && totalItemCursor >= numFolders) {
        resumedGif = startGifByIndex(totalItemCursor - numFolders);
      }
      if (!resumedGif) {
        nextImage();
        if (!isGifActive) drawFrame();
      }
    }
    return;
  }
  if (clockSchedule == 0) return;

  int m = minute();
  int s = second();
  if (s == 2 && m != lastTriggeredMinute) {
    bool due = (clockSchedule == 1) ||
               (clockSchedule == 2 && (m % 15 == 0)) ||
               (clockSchedule == 3 && (m % 30 == 0)) ||
               (clockSchedule == 4 && (m == 0));
    if (due) {
      lastTriggeredMinute = m;
      stopGifPlayback();
      periodicClockActive = true;
      periodicClockEndTime = millis() + 8000UL;
      initClock();
    }
  }
}

void processWebCommands() {
  handleUploadCore1Tasks();
  handleGameCore1Tasks();

   if (millis() - lastUptimeSaveMs >= 1800000UL) {
    saveTotalUptime();
  }

  if (pendingSkipReboot) {
    if (!framePowered || displayMode == 1 || playMode == 2 || (millis() - skipRequestedTime > 12000UL)) {
      commitSkipsAndReboot();
      return;
    }
  }

  portENTER_CRITICAL(&webMux);
  bool doNext = webCmdNext; webCmdNext = false;
  bool doPower = webCmdPowerToggle; webCmdPowerToggle = false;
  bool doResetWifi = webResetWifi; webResetWifi = false;
  int newBright = webSetBrightness; webSetBrightness = -1;
  int newPlay = webSetPlayMode; webSetPlayMode = -1;
  int newCycle = webSetCycleSetting; webSetCycleSetting = -1;
  int newDisp = webSetDisplayMode; webSetDisplayMode = -1;
  int newSched = webSetClockSched; webSetClockSched = -1;
  int qIdx = webQueueIndex; webQueueIndex = -1;
  portEXIT_CRITICAL(&webMux);

  if (qIdx >= 0) {
    queuedItemIndex = (queuedItemIndex == qIdx) ? -1 : qIdx;
  }

  if (doResetWifi) {
    saveTotalUptime();
    WiFiManager wm;
    wm.resetSettings();
    delay(300);
    ESP.restart();
  }

  if (doPower) {
    periodicClockActive = false;
    if (brightness == 0) {
      brightness = 1;
      stripSetBrightness();
      if (displayMode == 0) drawFrame();
      else initClock();
    } else {
      framePowered = !framePowered;
      if (!framePowered) framePowerDown();
      else initGameFrame();
    }
  }

  bool settingsChanged = false;
  if (newBright >= 1 && newBright <= 7) { brightness = newBright; stripSetBrightness(); settingsChanged = true; }
  if (newPlay >= 0 && newPlay <= 2) { playMode = newPlay; settingsChanged = true; }
  if (newCycle >= 1 && newCycle <= 8) { cycleTimeSetting = newCycle; setCycleTime(); settingsChanged = true; }
  if (newSched >= 0 && newSched <= 4) { clockSchedule = newSched; EEPROM.write(5, clockSchedule); settingsChanged = true; }

  if (newDisp >= 0 && newDisp <= 1 && newDisp != displayMode) {
    periodicClockActive = false;
    displayMode = newDisp;
    settingsChanged = true;
    if (framePowered) {
      if (displayMode == 1) {
        initClock();
      } else {
        clockShown = false;
        clockAnimationActive = false;
        nextImage();
        if (!isGifActive) drawFrame();
      }
    }
  }
  if (settingsChanged) saveSettingsToEEPROM();

  if (doNext && framePowered) {
    periodicClockActive = false;
    menuActive = false;
    chainIndex = -1;
    memset(chainRootFolder, 0, sizeof(chainRootFolder));
    sd.chdir("/");
    if (displayMode == 1) {
      displayMode = 0;
      clockShown = false;
      clockAnimationActive = false;
    }
    nextImage();
    if (!isGifActive) drawFrame();
  }

  checkPeriodicClock();
}
